//===--- CLAnalyze.cpp - The /analyze options of clang-cl -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-ANALYZE: all rules here are those of cl 14.51 (observed).
//
//===----------------------------------------------------------------------===//

#include "CLAnalyze.h"
#include "clang/Basic/DiagnosticDriver.h"
#include "clang/Driver/Driver.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Path.h"

using namespace clang;
using namespace clang::driver;
using namespace llvm::opt;

namespace {

enum class Form {
  NotAnalyze,
  Unknown, // D9002, but the analysis is on
  Plain,
  Off,
  Only,
  Quiet,
  NotQuiet,
  NoWX,
  NoExternal,
  Log,
  NoLog,
  FormatXML,
  FormatSarif,
  LogSuppressed,
  LogCompilerWarnings,
  HashName,
  Autolog,
  NoAutolog,
  AutologExt,
  Number,      // stacksize, max_paths
  Unsupported, // ruleset, plugin, ...
};

struct ParsedForm {
  Form F = Form::NotAnalyze;
  StringRef Value;
  /// The value is an argument of its own.
  bool Separate = false;
  /// As cl names it: /analyze:loga.xml.
  std::string Text;
};

} // namespace

static ParsedForm parseForm(const ArgList &Args, const Arg *A) {
  using namespace clang::options;
  ParsedForm P;
  switch (A->getOption().getID()) {
  case OPT__SLASH_analyze_:
    P.F = Form::Off;
    break;
  case OPT__SLASH_analyze:
    P.Value = A->getValue();
    P.F = llvm::StringSwitch<Form>(P.Value)
              .Case("", Form::Plain)
              .Case(":only", Form::Only)
              .Case(":quiet", Form::Quiet)
              .Case(":quiet-", Form::NotQuiet)
              .Case(":WX-", Form::NoWX)
              .Case(":external-", Form::NoExternal)
              .Case(":autolog", Form::Autolog)
              .Case(":autolog-", Form::NoAutolog)
              .Case(":sarif:hashname", Form::HashName)
              .Default(Form::Unknown);
    break;
  case OPT__SLASH_analyze_log:
    P.F = Form::Log;
    break;
  case OPT__SLASH_analyze_autolog_ext:
    P.F = Form::AutologExt;
    break;
  case OPT__SLASH_analyze_stacksize:
  case OPT__SLASH_analyze_max_paths:
    P.F = Form::Number;
    break;
  case OPT__SLASH_analyze_ruleset:
  case OPT__SLASH_analyze_external_ruleset:
  case OPT__SLASH_analyze_plugin:
  case OPT__SLASH_analyze_projectdirectory:
  case OPT__SLASH_analyze_rulesetdirectory:
    P.F = Form::Unsupported;
    break;
  default:
    return P;
  }
  if (A->getNumValues())
    P.Value = A->getValue();
  P.Separate = A->getNumValues() &&
               A->getOption().getKind() == Option::JoinedOrSeparateClass &&
               A->getSpelling() == Args.getArgString(A->getIndex());
  if (P.F == Form::Log && !P.Separate)
    P.F = llvm::StringSwitch<Form>(P.Value)
              .Case("-", Form::NoLog)
              .Case(":format:xml", Form::FormatXML)
              .Case(":format:sarif", Form::FormatSarif)
              .Case(":includesuppressed", Form::LogSuppressed)
              .Case(":compilerwarnings", Form::LogCompilerWarnings)
              .Default(Form::Log);
  P.Text = ("/" + A->getSpelling().drop_front() + P.Value).str();
  return P;
}

bool clang::driver::isCLAnalyzeOption(const ArgList &Args, const Arg *A) {
  return parseForm(Args, A).F != Form::NotAnalyze;
}

CLAnalyze clang::driver::getCLAnalyze(const ArgList &Args) {
  CLAnalyze R;
  for (const Arg *A : Args) {
    const ParsedForm P = parseForm(Args, A);
    if (P.F == Form::NotAnalyze)
      continue;
    // /analyze- forgets what came before it.
    if (P.F == Form::Off) {
      R = CLAnalyze();
      continue;
    }
    R.On = true;
    switch (P.F) {
    case Form::Only:
      R.Only = true;
      break;
    case Form::Quiet:
    case Form::NotQuiet:
      R.Quiet = P.F == Form::Quiet;
      break;
    case Form::NoWX:
      R.NoWX = true;
      break;
    case Form::NoExternal:
      R.NoExternal = true;
      break;
    case Form::Log:
      R.Log = P.Value;
      break;
    case Form::NoLog:
    case Form::NoAutolog:
      R.NoLog = true;
      break;
    case Form::FormatXML:
    case Form::FormatSarif:
      R.Sarif = P.F == Form::FormatSarif;
      break;
    case Form::Autolog:
      R.Autolog = true;
      break;
    case Form::AutologExt:
      R.LogExtension = P.Value;
      break;
    default:
      break;
    }
  }
  return R;
}

bool CLAnalyze::hasSingleLog() const {
  return On && !NoLog && !Log.empty() &&
         !llvm::sys::path::is_separator(Log.back());
}

std::string CLAnalyze::getLogName(const ArgList &Args, StringRef Source) const {
  if (!On || NoLog)
    return {};
  if (hasSingleLog())
    return Log.str();

  // The object's name without its extension.
  SmallString<128> Name;
  StringRef Fo;
  if (const Arg *A = Args.getLastArgNoClaim(options::OPT__SLASH_Fo))
    Fo = A->getValue();
  if (Fo.empty() || llvm::sys::path::is_separator(Fo.back())) {
    Name = Fo;
    llvm::sys::path::append(Name, llvm::sys::path::stem(Source));
  } else {
    Name = Fo;
    llvm::sys::path::replace_extension(Name, "");
  }
  if (!Log.empty()) {
    SmallString<128> InDirectory(Log);
    llvm::sys::path::append(InDirectory, llvm::sys::path::filename(Name));
    Name = InDirectory;
  }

  if (!LogExtension.empty()) {
    if (!LogExtension.starts_with("."))
      Name += '.';
    Name += LogExtension;
  } else if (Sarif) {
    Name += ".nativecodeanalysis.sarif";
  } else {
    Name += Autolog ? ".pftlog" : ".nativecodeanalysis.xml";
  }
  return std::string(Name);
}

void clang::driver::diagnoseCLAnalyze(
    const Driver &D, const ArgList &Args,
    llvm::function_ref<void(const Arg *)> Unknown) {
  const CLAnalyze State = getCLAnalyze(Args);

  // D8016 for the first pair only.
  bool Reported = false;
  auto Incompatible = [&](StringRef First, StringRef Second) {
    if (First.empty())
      return false;
    if (!Reported)
      D.Diag(diag::err_drv_cl_incompatible_options) << First << Second;
    Reported = true;
    return true;
  };
  auto Overrides = [&](StringRef Old, StringRef New) {
    D.Diag(diag::warn_drv_cl_overriding_option) << Old << New;
  };

  // The last form with a part in D9025, and those that exclude later ones.
  std::string Last, Only, Off, Quiet, Format, LogFile, Autolog, AutologExt;
  for (const Arg *A : Args) {
    const ParsedForm P = parseForm(Args, A);
    if (P.F == Form::NotAnalyze)
      continue;
    A->claim();
    if (P.F == Form::Unknown) {
      Unknown(A);
      continue;
    }
    // An option in place of the value.
    if (P.Separate && (P.Value.starts_with("/") || P.Value.starts_with("-"))) {
      D.Diag(diag::err_drv_cl_requires_argument)
          << ("/" + A->getSpelling().drop_front()).str();
      continue;
    }
    if (P.F == Form::NoExternal)
      continue;

    if (P.F == Form::Only) {
      Incompatible(Off, P.Text);
      Only = P.Text;
    } else if (P.F == Form::Off) {
      if (!Incompatible(Only, P.Text) && !Last.empty() && Last != P.Text)
        Overrides(Last, P.Text);
      Off = P.Text;
    } else if (!Last.empty() && Last == Off) {
      Overrides(Last, P.Text);
    }
    Last = P.Text;

    switch (P.F) {
    case Form::Off:
      Quiet.clear();
      Format.clear();
      LogFile.clear();
      Autolog.clear();
      AutologExt.clear();
      break;
    case Form::Quiet:
    case Form::NotQuiet:
      if (!Quiet.empty() && Quiet != P.Text)
        Overrides(Quiet, P.Text);
      Quiet = P.Text;
      break;
    case Form::FormatXML:
    case Form::FormatSarif:
      if (!Format.empty() && Format != P.Text)
        Overrides(Format, P.Text);
      Format = P.Text;
      break;
    case Form::Autolog:
    case Form::NoAutolog:
      Incompatible(LogFile, P.Text);
      Incompatible(AutologExt, P.Text);
      if (P.F == Form::Autolog)
        Autolog = P.Text;
      else
        Incompatible(Autolog, P.Text);
      break;
    case Form::AutologExt:
      Incompatible(Autolog, P.Text);
      AutologExt = P.Text;
      break;
    case Form::Log:
    case Form::NoLog:
      Incompatible(Autolog, P.Text);
      Incompatible(AutologExt, P.Text);
      if (P.F == Form::Log)
        LogFile = P.Text;
      break;
    case Form::Number: {
      unsigned long long N;
      if (P.Value.getAsInteger(10, N)) {
        D.Diag(diag::err_drv_cl_analyze_number)
            << P.Value << ("/" + A->getSpelling().drop_front()).str();
        break;
      }
      [[fallthrough]];
    }
    case Form::Unsupported:
    case Form::LogSuppressed:
    case Form::LogCompilerWarnings:
      // CLANG-CL-GAP(analyze): no rule sets, plugins or limits of cl's
      // analyzer, and the log holds the findings alone.
      if (State.On)
        D.Diag(diag::warn_drv_cl_analyze_ignored) << P.Text;
      break;
    case Form::HashName:
      // It names the SARIF logs, and changes nothing with XML.
      if (State.On && State.Sarif && !State.NoLog && !State.hasSingleLog())
        D.Diag(diag::warn_drv_cl_analyze_ignored) << P.Text;
      break;
    default:
      break;
    }
  }
}
