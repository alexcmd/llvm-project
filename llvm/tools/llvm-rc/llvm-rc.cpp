//===-- llvm-rc.cpp - Compile .rc scripts into .res -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Compile .rc scripts into .res files. This is intended to be a
// platform-independent port of Microsoft's rc.exe tool.
//
//===----------------------------------------------------------------------===//

#include "CodePageSupport.h"
#include "ResourceFileWriter.h"
#include "ResourceScriptCppFilter.h"
#include "ResourceScriptParser.h"
#include "ResourceScriptRcParser.h"
#include "ResourceScriptRcPreprocessor.h"
#include "ResourceScriptStmt.h"
#include "ResourceScriptToken.h"

#include "llvm/ADT/StringExtras.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Object/WindowsResource.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/LLVMDriver.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/PrettyStackTrace.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Signals.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"

#include <optional>
#include <system_error>

using namespace llvm;
using namespace llvm::rc;
using namespace llvm::opt;

namespace {

// Input options tables.

enum ID {
  OPT_INVALID = 0, // This is not a correct option ID.
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};

namespace rc_opt {
#define OPTTABLE_STR_TABLE_CODE
#include "Opts.inc"
#undef OPTTABLE_STR_TABLE_CODE

#define OPTTABLE_PREFIXES_TABLE_CODE
#include "Opts.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

static constexpr opt::OptTable::Info InfoTable[] = {
#define OPTION(...) LLVM_CONSTRUCT_OPT_INFO(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};
} // namespace rc_opt

class RcOptTable : public opt::GenericOptTable {
public:
  RcOptTable()
      : GenericOptTable(rc_opt::OptionStrTable, rc_opt::OptionPrefixesTable,
                        rc_opt::InfoTable,
                        /* IgnoreCase = */ true) {}
};

enum Windres_ID {
  WINDRES_INVALID = 0, // This is not a correct option ID.
#define OPTION(...) LLVM_MAKE_OPT_ID_WITH_ID_PREFIX(WINDRES_, __VA_ARGS__),
#include "WindresOpts.inc"
#undef OPTION
};

namespace windres_opt {
#define OPTTABLE_STR_TABLE_CODE
#include "WindresOpts.inc"
#undef OPTTABLE_STR_TABLE_CODE

#define OPTTABLE_PREFIXES_TABLE_CODE
#include "WindresOpts.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

static constexpr opt::OptTable::Info InfoTable[] = {
#define OPTION(...)                                                            \
  LLVM_CONSTRUCT_OPT_INFO_WITH_ID_PREFIX(WINDRES_, __VA_ARGS__),
#include "WindresOpts.inc"
#undef OPTION
};
} // namespace windres_opt

class WindresOptTable : public opt::GenericOptTable {
public:
  WindresOptTable()
      : GenericOptTable(windres_opt::OptionStrTable,
                        windres_opt::OptionPrefixesTable,
                        windres_opt::InfoTable,
                        /* IgnoreCase = */ false) {}
};

static ExitOnError ExitOnErr;
static FileRemover TempPreprocFile;
static FileRemover TempResFile;
[[noreturn]] static void fatalError(const Twine &Message) {
  errs() << Message << "\n";
  exit(1);
}

// openrt RC-MESSAGES: rc.exe's fatal error, "fatal error RC<code>: <text>"
// on standard output (observed).
[[noreturn]] static void rcFatal(unsigned Code, const Twine &Text) {
  outs() << "fatal error RC" << Code << ": " << Text << "\n";
  outs().flush();
  exit(1);
}

// openrt RC-OUTPUT-ON-ERROR: the output file of the rc mode. rc.exe creates it
// first (RC1109) and removes it, with what it had, on an error in the script or
// for a missing script (observed). Only a regular file is ever written to or
// removed: not a directory, a device, a read-only file, what a link points to
// (it is written to, but not removed) or a file that is also an input (which
// rc.exe destroys). The file gets its contents in the end.
class RcOutput {
public:
  ~RcOutput() {
    if (RemoveOnExit)
      (void)sys::fs::remove(Path);
  }

  void open(StringRef File) {
    Path = File.str();
    sys::fs::file_status Status, Target;
    std::error_code EC = sys::fs::status(Path, Status, /*follow=*/false);
    if (EC == std::errc::no_such_file_or_directory) {
      // Whether it can be created.
      int FD;
      if (sys::fs::openFileForWrite(Path, FD, sys::fs::CD_CreateNew))
        cannotCreate();
      (void)sys::Process::SafelyCloseFileDescriptor(FD);
      (void)sys::fs::remove(Path);
      return;
    }
    if (EC || isHiddenFile(Path))
      cannotCreate();
    // A link to nothing: the file is created.
    if (Status.type() == sys::fs::file_type::symlink_file &&
        sys::fs::status(Path, Target) == std::errc::no_such_file_or_directory)
      return;
    if (StringRef(Path).equals_insensitive("nul"))
      rcFatal(2180, "unable to open temporary file");
    int FD;
    if (sys::fs::status(Path, Target) || !sys::fs::is_regular_file(Target) ||
        sys::fs::openFileForWrite(Path, FD, sys::fs::CD_OpenExisting))
      cannotCreate();
    (void)sys::Process::SafelyCloseFileDescriptor(FD);
    Existing = fileIdentity(Path);
    RemoveOnExit = sys::fs::is_regular_file(Status);
  }

  /// A file that is read.
  void checkInput(StringRef File) {
    if (!Existing || fileIdentity(File) != Existing)
      return;
    RemoveOnExit = false;
    outs() << "fatal error : output file " << Path << " is also an input\n";
    outs().flush();
    exit(1);
  }

  /// What rc.exe does for a bad option after /fo.
  void removeOld(StringRef File) {
    sys::fs::file_status Status;
    if (!sys::fs::status(File, Status, /*follow=*/false) &&
        sys::fs::is_regular_file(Status)) {
      Path = File.str();
      RemoveOnExit = true;
    }
  }

  void commit(StringRef Contents) {
    RemoveOnExit |= !sys::fs::exists(Path);
    int FD;
    if (sys::fs::openFileForWrite(Path, FD, sys::fs::CD_OpenAlways) ||
        sys::fs::resize_file(FD, 0))
      cannotCreate();
    raw_fd_ostream OS(FD, /*shouldClose=*/true);
    OS << Contents;
    OS.close();
    if (OS.has_error()) {
      errs() << "llvm-rc: error writing " << Path << ": "
             << OS.error().message() << "\n";
      OS.clear_error();
      exit(1);
    }
    RemoveOnExit = false;
  }

private:
  [[noreturn]] void cannotCreate() {
    RemoveOnExit = false;
    rcFatal(1109, "error creating " + Path);
  }

  std::string Path;
  std::optional<FileIdentity> Existing;
  bool RemoveOnExit = false;
};
static RcOutput Output;

std::string createTempFile(const Twine &Prefix, StringRef Suffix) {
  std::error_code EC;
  SmallString<128> FileName;
  if ((EC = sys::fs::createTemporaryFile(Prefix, Suffix, FileName)))
    fatalError("Unable to create temp file: " + EC.message());
  return static_cast<std::string>(FileName);
}

ErrorOr<std::string> findClang(const char *Argv0, StringRef Triple) {
  // This just needs to be some symbol in the binary.
  void *P = (void*) (intptr_t) findClang;
  std::string MainExecPath = llvm::sys::fs::getMainExecutable(Argv0, P);
  if (MainExecPath.empty())
    MainExecPath = Argv0;

  ErrorOr<std::string> Path = std::error_code();
  std::string TargetClang = (Triple + "-clang").str();
  std::string VersionedClang = ("clang-" + Twine(LLVM_VERSION_MAJOR)).str();
  for (const auto *Name :
       {TargetClang.c_str(), VersionedClang.c_str(), "clang", "clang-cl"}) {
    for (const StringRef Parent :
         {llvm::sys::path::parent_path(MainExecPath),
          llvm::sys::path::parent_path(Argv0)}) {
      // Look for various versions of "clang" first in the MainExecPath parent
      // directory and then in the argv[0] parent directory.
      // On Windows (but not Unix) argv[0] is overwritten with the eqiuvalent
      // of MainExecPath by InitLLVM.
      Path = sys::findProgramByName(Name, Parent);
      if (Path)
        return Path;
    }
  }

  // If no parent directory known, or not found there, look everywhere in PATH
  for (const auto *Name : {"clang", "clang-cl"}) {
    Path = sys::findProgramByName(Name);
    if (Path)
      return Path;
  }
  return Path;
}

bool isUsableArch(Triple::ArchType Arch) {
  switch (Arch) {
  case Triple::x86:
  case Triple::x86_64:
  case Triple::arm:
  case Triple::thumb:
  case Triple::aarch64:
    // These work properly with the clang driver, setting the expected
    // defines such as _WIN32 etc.
    return true;
  default:
    // Other archs aren't set up for use with windows as target OS, (clang
    // doesn't define e.g. _WIN32 etc), so with them we need to set a
    // different default arch.
    return false;
  }
}

Triple::ArchType getDefaultFallbackArch() {
  return Triple::x86_64;
}

std::string getMingwTriple() {
  Triple T(sys::getDefaultTargetTriple());
  if (!isUsableArch(T.getArch()))
    T.setArch(getDefaultFallbackArch());
  if (T.isOSCygMing())
    return T.str();
  // Write out the literal form of the vendor/env here, instead of
  // constructing them with enum values (which end up with them in
  // normalized form). The literal form of the triple can matter for
  // finding include files.
  return (Twine(T.getArchName()) + "-w64-mingw32").str();
}

enum Format { Rc, Res, Coff, Unknown };

struct RcOptions {
  bool Preprocess = true;
  bool PrintCmdAndExit = false;
  std::string Triple;
  std::optional<std::string> Preprocessor;
  std::vector<std::string> PreprocessArgs;
  // The rc mode: /d, /u and /p.
  std::vector<std::string> Defines, Undefines;
  bool OnlyPreprocess = false, Utf8Only = false;

  std::string InputFile;
  Format InputFormat = Rc;
  std::string OutputFile;
  Format OutputFormat = Res;

  bool IsWindres = false;
  bool BeVerbose = false;
  WriterParams Params;
  bool AppendNull = false;
  bool IsDryRun = false;
  // Set the default language; choose en-US arbitrarily.
  unsigned LangId = (/*PrimaryLangId*/ 0x09) | (/*SubLangId*/ 0x01 << 10);
};

// The windres mode: clang, or the preprocessor that was asked for.
void preprocess(StringRef Src, StringRef Dst, const RcOptions &Opts,
                const char *Argv0) {
  std::string Clang;
  if (Opts.PrintCmdAndExit || Opts.Preprocessor) {
    Clang = "clang";
  } else {
    ErrorOr<std::string> ClangOrErr = findClang(Argv0, Opts.Triple);
    if (ClangOrErr) {
      Clang = *ClangOrErr;
    } else {
      errs() << "llvm-rc: Unable to find clang for preprocessing."
             << "\n";
      errs() << "Pass --no-preprocess to disable preprocessing.\n";
      fatalError("llvm-rc: Unable to preprocess.");
    }
  }

  SmallVector<StringRef, 8> Args = {
      Clang, "--driver-mode=gcc", "-target", Opts.Triple, "-E",
      "-xc", "-DRC_INVOKED"};
  std::string PreprocessorExecutable;
  if (Opts.Preprocessor) {
    Args.clear();
    Args.push_back(*Opts.Preprocessor);
    if (!sys::fs::can_execute(Args[0])) {
      if (auto P = sys::findProgramByName(Args[0])) {
        PreprocessorExecutable = *P;
        Args[0] = PreprocessorExecutable;
      }
    }
  }
  llvm::append_range(Args, Opts.PreprocessArgs);
  Args.push_back(Src);
  Args.push_back("-o");
  Args.push_back(Dst);
  if (Opts.PrintCmdAndExit || Opts.BeVerbose) {
    for (const auto &A : Args) {
      outs() << " ";
      sys::printArg(outs(), A, Opts.PrintCmdAndExit);
    }
    outs() << "\n";
    if (Opts.PrintCmdAndExit)
      exit(0);
  }
  // The llvm Support classes don't handle reading from stdout of a child
  // process; otherwise we could avoid using a temp file.
  std::string ErrMsg;
  int Res =
      sys::ExecuteAndWait(Args[0], Args, /*Env=*/std::nullopt, /*Redirects=*/{},
                          /*SecondsToWait=*/0, /*MemoryLimit=*/0, &ErrMsg);
  if (Res) {
    if (!ErrMsg.empty())
      fatalError("llvm-rc: Preprocessing failed: " + ErrMsg);
    else
      fatalError("llvm-rc: Preprocessing failed.");
  }
}

static std::pair<bool, std::string> isWindres(llvm::StringRef Argv0) {
  StringRef ProgName = llvm::sys::path::stem(Argv0);
  // x86_64-w64-mingw32-windres -> x86_64-w64-mingw32, windres
  // llvm-rc -> "", llvm-rc
  // aarch64-w64-mingw32-llvm-windres-10.exe -> aarch64-w64-mingw32, llvm-windres
  ProgName = ProgName.rtrim("0123456789.-");
  if (!ProgName.consume_back_insensitive("windres"))
    return std::make_pair<bool, std::string>(false, "");
  ProgName.consume_back_insensitive("llvm-");
  ProgName.consume_back_insensitive("-");
  return std::make_pair<bool, std::string>(true, ProgName.str());
}

Format parseFormat(StringRef S) {
  Format F = StringSwitch<Format>(S.lower())
                 .Case("rc", Rc)
                 .Case("res", Res)
                 .Case("coff", Coff)
                 .Default(Unknown);
  if (F == Unknown)
    fatalError("Unable to parse '" + Twine(S) + "' as a format");
  return F;
}

void deduceFormat(Format &Dest, StringRef File) {
  Format F = StringSwitch<Format>(sys::path::extension(File.lower()))
                 .Case(".rc", Rc)
                 .Case(".res", Res)
                 .Case(".o", Coff)
                 .Case(".obj", Coff)
                 .Default(Unknown);
  if (F != Unknown)
    Dest = F;
}

std::string unescape(StringRef S) {
  std::string Out;
  Out.reserve(S.size());
  for (int I = 0, E = S.size(); I < E; I++) {
    if (S[I] == '\\') {
      if (I + 1 < E)
        Out.push_back(S[++I]);
      else
        fatalError("Unterminated escape");
      continue;
    } else if (S[I] == '"') {
      // This eats an individual unescaped quote, like a shell would do.
      continue;
    }
    Out.push_back(S[I]);
  }
  return Out;
}

RcOptions parseWindresOptions(ArrayRef<const char *> ArgsArr,
                              ArrayRef<const char *> InputArgsArray,
                              std::string Prefix) {
  WindresOptTable T;
  RcOptions Opts;
  unsigned MAI, MAC;
  opt::InputArgList InputArgs = T.ParseArgs(ArgsArr, MAI, MAC);

  Opts.IsWindres = true;

  // The tool prints nothing when invoked with no command-line arguments.
  if (InputArgs.hasArg(WINDRES_help)) {
    T.printHelp(outs(), "windres [options] file...",
                "LLVM windres (GNU windres compatible)", false, true);
    exit(0);
  }

  if (InputArgs.hasArg(WINDRES_version)) {
    outs() << "llvm-windres, compatible with GNU windres\n";
    cl::PrintVersionMessage();
    exit(0);
  }

  std::vector<std::string> FileArgs = InputArgs.getAllArgValues(WINDRES_INPUT);
  llvm::append_range(FileArgs, InputArgsArray);

  if (InputArgs.hasArg(WINDRES_input)) {
    Opts.InputFile = InputArgs.getLastArgValue(WINDRES_input).str();
  } else if (!FileArgs.empty()) {
    Opts.InputFile = FileArgs.front();
    FileArgs.erase(FileArgs.begin());
  } else {
    // TODO: GNU windres takes input on stdin in this case.
    fatalError("Missing input file");
  }

  if (InputArgs.hasArg(WINDRES_output)) {
    Opts.OutputFile = InputArgs.getLastArgValue(WINDRES_output).str();
  } else if (!FileArgs.empty()) {
    Opts.OutputFile = FileArgs.front();
    FileArgs.erase(FileArgs.begin());
  } else {
    // TODO: GNU windres writes output in rc form to stdout in this case.
    fatalError("Missing output file");
  }

  if (InputArgs.hasArg(WINDRES_input_format)) {
    Opts.InputFormat =
        parseFormat(InputArgs.getLastArgValue(WINDRES_input_format));
  } else {
    deduceFormat(Opts.InputFormat, Opts.InputFile);
  }
  if (Opts.InputFormat == Coff)
    fatalError("Unsupported input format");

  if (InputArgs.hasArg(WINDRES_output_format)) {
    Opts.OutputFormat =
        parseFormat(InputArgs.getLastArgValue(WINDRES_output_format));
  } else {
    // The default in windres differs from the default in RcOptions
    Opts.OutputFormat = Coff;
    deduceFormat(Opts.OutputFormat, Opts.OutputFile);
  }
  if (Opts.OutputFormat == Rc)
    fatalError("Unsupported output format");
  if (Opts.InputFormat == Opts.OutputFormat) {
    outs() << "Nothing to do.\n";
    exit(0);
  }

  Opts.PrintCmdAndExit = InputArgs.hasArg(WINDRES__HASH_HASH_HASH);
  Opts.Preprocess = !InputArgs.hasArg(WINDRES_no_preprocess);
  Triple TT(Prefix);
  if (InputArgs.hasArg(WINDRES_target)) {
    StringRef Value = InputArgs.getLastArgValue(WINDRES_target);
    if (Value == "pe-i386")
      Opts.Triple = "i686-w64-mingw32";
    else if (Value == "pe-x86-64")
      Opts.Triple = "x86_64-w64-mingw32";
    else
      // Implicit extension; if the --target value isn't one of the known
      // BFD targets, allow setting the full triple string via this instead.
      Opts.Triple = Value.str();
  } else if (TT.getArch() != Triple::UnknownArch)
    Opts.Triple = Prefix;
  else
    Opts.Triple = getMingwTriple();

  for (const auto *Arg :
       InputArgs.filtered(WINDRES_include_dir, WINDRES_define, WINDRES_undef,
                          WINDRES_preprocessor_arg)) {
    // GNU windres passes the arguments almost as-is on to popen() (it only
    // backslash escapes spaces in the arguments), where a shell would
    // unescape backslash escapes for quotes and similar. This means that
    // when calling GNU windres, callers need to double escape chars like
    // quotes, e.g. as -DSTRING=\\\"1.2.3\\\".
    //
    // Exactly how the arguments are interpreted depends on the platform
    // though - but the cases where this matters (where callers would have
    // done this double escaping) probably is confined to cases like these
    // quoted string defines, and those happen to work the same across unix
    // and windows.
    //
    // If GNU windres is executed with --use-temp-file, it doesn't use
    // popen() to invoke the preprocessor, but uses another function which
    // actually preserves tricky characters better. To mimic this behaviour,
    // don't unescape arguments here.
    std::string Value = Arg->getValue();
    if (!InputArgs.hasArg(WINDRES_use_temp_file))
      Value = unescape(Value);
    switch (Arg->getOption().getID()) {
    case WINDRES_include_dir:
      // Technically, these are handled the same way as e.g. defines, but
      // the way we consistently unescape the unix way breaks windows paths
      // with single backslashes. Alternatively, our unescape function would
      // need to mimic the platform specific command line parsing/unescaping
      // logic.
      Opts.Params.Include.push_back(Arg->getValue());
      Opts.PreprocessArgs.push_back("-I");
      Opts.PreprocessArgs.push_back(Arg->getValue());
      break;
    case WINDRES_define:
      Opts.PreprocessArgs.push_back("-D");
      Opts.PreprocessArgs.push_back(Value);
      break;
    case WINDRES_undef:
      Opts.PreprocessArgs.push_back("-U");
      Opts.PreprocessArgs.push_back(Value);
      break;
    case WINDRES_preprocessor_arg:
      Opts.PreprocessArgs.push_back(Value);
      break;
    }
  }
  if (InputArgs.hasArg(WINDRES_preprocessor))
    Opts.Preprocessor = InputArgs.getLastArgValue(WINDRES_preprocessor);

  Opts.Params.CodePage = CpWin1252; // Different default
  if (InputArgs.hasArg(WINDRES_codepage)) {
    if (InputArgs.getLastArgValue(WINDRES_codepage)
            .getAsInteger(0, Opts.Params.CodePage))
      fatalError("Invalid code page: " +
                 InputArgs.getLastArgValue(WINDRES_codepage));
  }
  if (InputArgs.hasArg(WINDRES_language)) {
    StringRef Val = InputArgs.getLastArgValue(WINDRES_language);
    Val.consume_front_insensitive("0x");
    if (Val.getAsInteger(16, Opts.LangId))
      fatalError("Invalid language id: " +
                 InputArgs.getLastArgValue(WINDRES_language));
  }

  Opts.BeVerbose = InputArgs.hasArg(WINDRES_verbose);

  return Opts;
}

// openrt RC-OPTIONS: the options of rc.exe, read as it reads them (observed):
// the options without a value may be in one argument ("/rxv"), the others take
// the rest of the argument or the next one; "@file" where an option could be
// has more arguments. Every option becomes an argument of its own (with its
// value in another one); the options that only llvm-rc has stay as they are.
static void splitRcOptions(ArrayRef<const char *> Args, StringSaver &Saver,
                           SmallVectorImpl<const char *> &Out) {
  // Of "@file": they are not looked at again for an "@".
  std::vector<std::pair<const char *, bool>> Queue;
  for (const char *Arg : llvm::reverse(Args))
    Queue.emplace_back(Arg, false);
  auto Add = [&](StringRef S) { Out.push_back(Saver.save(S).data()); };
  while (!Queue.empty()) {
    auto [Ptr, IsOfFile] = Queue.back();
    Queue.pop_back();
    StringRef Arg = Ptr;
    if (Arg.empty()) { // A script (an option table drops it).
      Add(".RC");
      continue;
    }
    if (Arg.starts_with("@")) {
      if (IsOfFile)
        rcFatal(1107, "invalid usage; use RC /? for Help");
      auto File = MemoryBuffer::getFile(Arg.drop_front(), /*IsText=*/false,
                                        /*RequiresNullTerminator=*/false);
      if (!File || sys::fs::is_directory(Arg.drop_front()))
        rcFatal(1110, "could not open " + Arg.drop_front());
      // Words, in the ANSI code page. A quote keeps white space in its line in
      // a word and is part of it.
      StringRef Bytes =
          (*File)->getBuffer().take_until([](char C) { return C == 0; });
      std::string Text;
      if (!decodeToUtf8(0, Bytes, Text))
        Text = Bytes.str();
      std::vector<std::pair<const char *, bool>> Words;
      for (StringRef Rest = Text;;) {
        Rest = Rest.ltrim(" \t\r\n");
        if (Rest.empty())
          break;
        size_t I = 0;
        bool Quoted = false;
        for (; I < Rest.size(); ++I) {
          if (Rest[I] == '\r' || Rest[I] == '\n' ||
              (!Quoted && (Rest[I] == ' ' || Rest[I] == '\t')))
            break;
          Quoted ^= Rest[I] == '"';
        }
        Words.emplace_back(Saver.save(Rest.take_front(I)).data(), true);
        Rest = Rest.drop_front(I);
      }
      Queue.insert(Queue.end(), Words.rbegin(), Words.rend());
      continue;
    }
    StringRef Name = Arg.drop_front();
    if ((Arg[0] != '-' && Arg[0] != '/') ||
        Name.equals_insensitive("no-preprocess") ||
        Name.equals_insensitive("dry-run") || Name == "###" ||
        Name.equals_insensitive("nologo")) {
      Add(Arg);
      continue;
    }
#ifndef _WIN32
    // A path.
    if (Arg[0] == '/' && sys::fs::exists(Arg)) {
      Add(Arg);
      continue;
    }
#endif
    // How an option that is not the first one in the argument is called.
    std::string Prefix = Arg.take_front(1).str();
    auto Invalid = [&]() {
      rcFatal(1106, "invalid option: " + Twine(Prefix) + Name);
    };
    if (Name.empty())
      Invalid();
    while (!Name.empty()) {
      char C = toLower(Name[0]);
      if (C == '?' || C == 'h') {
        Add("/?");
        break;
      }
      // (/a and /t are for tools that are gone.)
      if (StringRef("arvxwynpt8").contains(C)) {
        if (C != 'a')
          Add(("/" + Twine(C)).str());
        Name = Name.drop_front();
        // "/tp:..."
        if (C == 't')
          break;
        Prefix = "-";
        continue;
      }
      size_t Length = 1;
      if (Name.starts_with_insensitive("fo") ||
          Name.starts_with_insensitive("fm") ||
          Name.starts_with_insensitive("ln") ||
          Name.starts_with_insensitive("sl"))
        Length = 2;
      else if (C == 'f')
        rcFatal(1103, "invalid option, " + Twine(Prefix) + Name);
      else if (!StringRef("dulicqgsz").contains(C))
        Invalid();
      StringRef Value = Name.drop_front(Length);
      if (C == 's' && Length == 1 && !Value.empty()) {
        outs() << "warning RC1106: invalid option: " << Prefix << Name
               << " will be ignored.\n";
        break;
      }
      std::string Option = ("/" + Name.take_front(Length)).str();
      Name = "";
      if (Value.empty() || C == 'q') {
        if (Queue.empty())
          rcFatal(1107, "invalid usage; use RC /? for Help");
        Value = Queue.back().first;
        Queue.pop_back();
      }
      if (C == 'z')
        rcFatal(1212,
                "invalid option - /z argument missing substitute font name");
      if (C == 's' && Length == 1)
        break;
      if (C == 'g') { // Only /g1 is one.
        if (Value != "1")
          rcFatal(1203, "invalid language ID or language name specified.");
        break;
      }
      Add(Option);
      Add(Value);
    }
  }
}

RcOptions parseRcOptions(ArrayRef<const char *> ArgsArr,
                         ArrayRef<const char *> InputArgsArray) {
  // rc.exe does nothing then.
  if (ArgsArr.empty() && InputArgsArray.empty())
    exit(0);
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  SmallVector<const char *, 32> Args;
  splitRcOptions(ArgsArr, Saver, Args);
  RcOptTable T;
  RcOptions Opts;
  unsigned MAI, MAC;
  opt::InputArgList InputArgs = T.ParseArgs(Args, MAI, MAC);

  if (InputArgs.hasArg(OPT_help)) {
    T.printHelp(outs(), "llvm-rc [options] file...", "LLVM Resource Converter",
                false);
    exit(0);
  }

  std::vector<std::string> InArgsInfo = InputArgs.getAllArgValues(OPT_INPUT);
  llvm::append_range(InArgsInfo, InputArgsArray);
  if (InArgsInfo.size() != 1)
    rcFatal(1107, "invalid usage; use RC /? for Help");

  // A bad option that comes after /fo: the output file is removed.
  auto BadOption = [&](const opt::Arg *Bad, unsigned Code, const Twine &Text) {
    const opt::Arg *Out = nullptr;
    for (const opt::Arg *A : InputArgs.filtered(OPT_fileout))
      if (A->getIndex() < Bad->getIndex())
        Out = A;
    if (Out && !InputArgs.hasArg(OPT_dry_run) &&
        !sys::fs::equivalent(Out->getValue(), InArgsInfo[0]))
      Output.removeOld(Out->getValue());
    rcFatal(Code, Text);
  };

  Opts.PrintCmdAndExit = InputArgs.hasArg(OPT__HASH_HASH_HASH);
  Opts.Defines = InputArgs.getAllArgValues(OPT_define);
  Opts.Undefines = InputArgs.getAllArgValues(OPT_undef);

  // rc.exe looks for a script without an extension with this one.
  Opts.InputFile = InArgsInfo[0];
  if (!sys::path::has_extension(Opts.InputFile)) {
    std::string Upper = Opts.InputFile + ".RC";
    std::string Lower = Opts.InputFile + ".rc";
    Opts.InputFile =
        !sys::fs::exists(Upper) && sys::fs::exists(Lower) ? Lower : Upper;
  }
  Opts.BeVerbose = InputArgs.hasArg(OPT_verbose);
  Opts.Preprocess = !InputArgs.hasArg(OPT_no_preprocess);
  Opts.OnlyPreprocess = Opts.Preprocess && InputArgs.hasArg(OPT_preprocess);
  Opts.Params.Include = InputArgs.getAllArgValues(OPT_includepath);
  Opts.Params.NoInclude = InputArgs.hasArg(OPT_noinclude);
  // openrt RC-DEFAULT-CODEPAGE: rc.exe reads a script without /c in the ANSI
  // code page (observed, SDK 10.0.26100 rc.exe on a 1252 host: the UTF-8
  // bytes C2 A9 of "(c)" become U+00C2 U+00A9, no error); llvm-rc refused any
  // non-ASCII byte without /C. The default is 1252, as in the windres mode,
  // fixed so that a build does not depend on the host locale.
  Opts.Params.CodePage = InputArgs.hasArg(OPT_utf8) ? CpUtf8 : CpWin1252;
  // openrt RC-CODEPAGE-OPTION: the code pages /c takes, as rc.exe: 1252, 65001
  // and the other Windows pages (observed: /c1251, /c932, /c437 build; /c0 is
  // RC1205, /c1200 and /c12345 are RC1206). The multi-byte pages exist only on
  // a Windows host.
  Opts.Utf8Only = InputArgs.hasArg(OPT_utf8);
  if (const opt::Arg *A = InputArgs.getLastArg(OPT_codepage)) {
    // What is after the number is not looked at.
    StringRef Value = StringRef(A->getValue()).ltrim();
    if (Value.consumeInteger(10, Opts.Params.CodePage) ||
        Opts.Params.CodePage == 0)
      BadOption(A, 1205, "invalid code page");
    if (Opts.Utf8Only)
      BadOption(A, 1236,
                "Invalid option - a code page cannot be specified in "
                "UTF-8-only mode.");
    if (Opts.Params.CodePage == 1200 ||
        !isValidCodePage(uint32_t(Opts.Params.CodePage)))
      BadOption(A, 1206, "code page specified on command line not in registry");
  }
  Opts.IsDryRun = InputArgs.hasArg(OPT_dry_run);
  if (!Opts.IsDryRun) {
    // The last one counts.
    Opts.OutputFile = InputArgs.getLastArgValue(OPT_fileout).str();
    if (Opts.OutputFile.empty()) {
      SmallString<128> OutputFile(Opts.InputFile);
      llvm::sys::fs::make_absolute(OutputFile);
      llvm::sys::path::replace_extension(OutputFile, "res");
      Opts.OutputFile = std::string(OutputFile);
    }
  }
  for (const opt::Arg *A : InputArgs.filtered(OPT_sl)) {
    // (The limit is not applied.)
    unsigned Percent = 0;
    StringRef Number = StringRef(A->getValue()).ltrim();
    if (Number.consumeInteger(10, Percent) || Percent < 1 || Percent > 100)
      BadOption(A, 1235,
                "invalid option - string length limit percentage should be "
                "between 1 and 100 inclusive");
  }
  Opts.AppendNull = InputArgs.hasArg(OPT_add_null);
  if (const opt::Arg *A = InputArgs.getLastArg(OPT_lang_id, OPT_lang_name)) {
    StringRef Val = A->getValue();
    bool Bad;
    if (A->getOption().matches(OPT_lang_name)) {
      Opts.LangId = languageOfLocale(Val);
      Bad = Opts.LangId == 0;
    } else {
      // (Digits in front; their low 16 bits.)
      Val.consume_front_insensitive("0x");
      Bad = Val.take_while(isHexDigit).empty();
      Opts.LangId = 0;
      for (char C : Val.take_while(isHexDigit))
        Opts.LangId = (Opts.LangId << 4 | hexDigitValue(C)) & 0xFFFF;
    }
    if (Bad)
      BadOption(A, 1203, "invalid language ID or language name specified.");
  }
  return Opts;
}

RcOptions getOptions(const char *Argv0, ArrayRef<const char *> ArgsArr,
                     ArrayRef<const char *> InputArgs) {
  std::string Prefix;
  bool IsWindres;
  std::tie(IsWindres, Prefix) = isWindres(Argv0);
  if (IsWindres)
    return parseWindresOptions(ArgsArr, InputArgs, Prefix);
  else
    return parseRcOptions(ArgsArr, InputArgs);
}

static void printTokens(ArrayRef<RCToken> Tokens) {
  const Twine TokenNames[] = {
#define TOKEN(Name) #Name,
#define SHORT_TOKEN(Name, Ch) #Name,
#include "ResourceScriptTokenList.def"
  };

  for (const RCToken &Token : Tokens) {
    outs() << TokenNames[static_cast<int>(Token.kind())] << ": "
           << Token.value();
    if (Token.kind() == RCToken::Kind::Int)
      outs() << "; int value = " << Token.intValue();

    outs() << "\n";
  }
}

void doWindres(std::string Src, std::string Dest, RcOptions &Opts,
          const char *Argv0) {
  std::string PreprocessedFile = Src;
  if (Opts.Preprocess) {
    std::string OutFile = createTempFile("preproc", "rc");
    TempPreprocFile.setFile(OutFile);
    preprocess(Src, OutFile, Opts, Argv0);
    PreprocessedFile = OutFile;
  }

  // Read and tokenize the input file.
  ErrorOr<std::unique_ptr<MemoryBuffer>> File =
      MemoryBuffer::getFile(PreprocessedFile, /*IsText=*/true);
  if (!File) {
    fatalError("Error opening file '" + Twine(PreprocessedFile) +
               "': " + File.getError().message());
  }

  std::unique_ptr<MemoryBuffer> FileContents = std::move(*File);
  StringRef Contents = FileContents->getBuffer();

  std::string FilteredContents = filterCppOutput(Contents);
  std::vector<RCToken> Tokens =
      ExitOnErr(tokenizeRC(FilteredContents, Opts.IsWindres));

  if (Opts.BeVerbose)
    printTokens(Tokens);

  WriterParams &Params = Opts.Params;
  SmallString<128> InputFile(Src);
  llvm::sys::fs::make_absolute(InputFile);
  Params.InputFilePath = InputFile;

  switch (Params.CodePage) {
  case CpAcp:
  case CpWin1252:
  case CpUtf8:
    break;
  default:
    fatalError("Unsupported code page, only 0, 1252 and 65001 are supported!");
  }

  std::unique_ptr<ResourceFileWriter> Visitor;

  if (!Opts.IsDryRun) {
    std::error_code EC;
    std::unique_ptr<raw_pwrite_stream> Out;
    auto FOut = std::make_unique<raw_fd_ostream>(
        Dest, EC, sys::fs::FA_Read | sys::fs::FA_Write);
    if (EC)
      fatalError("Error opening output file '" + Dest + "': " + EC.message());
    // A device is written to in the end.
    if (FOut->supportsSeeking())
      Out = std::move(FOut);
    else
      Out = std::make_unique<buffer_unique_ostream>(std::move(FOut));
    Visitor = std::make_unique<ResourceFileWriter>(Params, std::move(Out));
    Visitor->AppendNull = Opts.AppendNull;

    ExitOnErr(NullResource().visit(Visitor.get()));

    unsigned PrimaryLangId = Opts.LangId & 0x3ff;
    unsigned SubLangId = Opts.LangId >> 10;
    ExitOnErr(LanguageResource(PrimaryLangId, SubLangId).visit(Visitor.get()));
  }

  rc::RCParser Parser{std::move(Tokens)};
  while (!Parser.isEof()) {
    auto Resource = ExitOnErr(Parser.parseSingleResource());
    if (Opts.BeVerbose)
      Resource->log(outs());
    if (!Opts.IsDryRun)
      ExitOnErr(Resource->visit(Visitor.get()));
  }

  // STRINGTABLE resources come at the very end.
  if (!Opts.IsDryRun)
    ExitOnErr(Visitor->dumpAllStringTables());
}

// The rc mode: what rc.exe accepts, its messages and its output.
void doRc(std::string Src, std::string Dest, RcOptions &Opts) {
  if (Opts.PrintCmdAndExit) // There are no commands.
    exit(0);
  if (!Opts.IsDryRun && !Opts.OnlyPreprocess)
    Output.open(Dest);
  ErrorOr<std::unique_ptr<MemoryBuffer>> File = MemoryBuffer::getFile(
      Src, /*IsText=*/false, /*RequiresNullTerminator=*/false);
  if (!File || sys::fs::is_directory(Src))
    rcFatal(1110, "could not open " + Src);
  Output.checkInput(Src);

  WriterParams &Params = Opts.Params;
  auto OnRead = [](StringRef Name) { Output.checkInput(Name); };
  auto Exit = [](int Code) { exit(Code); };
  RcPreprocessorOptions PP;
  PP.File = Src;
  PP.CodePage = Params.CodePage;
  PP.Utf8Only = Opts.Utf8Only;
  PP.Defines = Opts.Defines;
  PP.Undefines = Opts.Undefines;
  PP.IncludeDirs = Params.Include;
  PP.NoPreprocess = !Opts.Preprocess;
  PP.OnRead = OnRead;
  PP.Exit = Exit;
  if (!Params.NoInclude)
    if (std::optional<std::string> Inc = sys::Process::GetEnv("INCLUDE")) {
      SmallVector<StringRef, 8> Dirs;
      StringRef(*Inc).split(Dirs, ";", /*MaxSplit=*/-1, /*KeepEmpty=*/false);
      for (StringRef Dir : Dirs)
        PP.IncludeDirs.push_back(Dir.str());
    }

  // /p: as rc.exe, UTF-16, in the current directory.
  std::string PreprocessedName = (sys::path::stem(Src) + ".rcpp").str();
  auto Write = [&](StringRef Text) {
    SmallVector<UTF16, 0> Units;
    std::string Bytes;
    SmallVector<StringRef, 0> Parts;
    Text.split(Parts, SpliceBreak);
    for (size_t I = 0; I != Parts.size(); ++I) {
      if (I) // A bare newline.
        Units.push_back(0);
      utf8ToUtf16(Parts[I], Units);
    }
    for (size_t I = 0; I != Units.size(); ++I) {
      if (Units[I] == '\r')
        continue;
      if (Units[I] == '\n')
        Bytes.append("\r\0", 2);
      UTF16 C = Units[I] ? Units[I] : '\n';
      Bytes.push_back(char(C & 0xFF));
      Bytes.push_back(char(C >> 8));
    }
    Output.open(PreprocessedName);
    Output.checkInput(Src);
    Output.commit(Bytes);
  };
  if (Opts.OnlyPreprocess)
    PP.OnErrors = Write;

  std::string Preprocessed = preprocessRcScript((*File)->getBuffer(), PP);
  if (Opts.OnlyPreprocess) {
    Write(Preprocessed);
    outs() << "\nPreprocessed file created in: " << PreprocessedName << "\n\n";
    outs().flush();
    exit(1);
  }

  RcScript Script = readPreprocessed(Preprocessed, PP);
  Params.RcMode = true;
  Params.OnRead = OnRead;
  Params.ScriptBegin = Script.Text.data();
  Params.ScriptEnd = Script.Text.data() + Script.Text.size();
  // openrt RC-PRAGMA-CODEPAGE: see readPreprocessed.
  for (const auto &[Offset, CP] : Script.CodePages)
    Params.CodePageChanges.emplace_back(Script.Text.data() + Offset, CP);

  if (Opts.BeVerbose) {
    // The parser of the rc mode reads tokens as it goes; this is for show.
    auto TokensOrErr = tokenizeRC(Script.Text, /*IsWindres=*/false);
    if (TokensOrErr)
      printTokens(*TokensOrErr);
    else
      consumeError(TokensOrErr.takeError());
  }

  SmallString<128> InputFile(Src);
  llvm::sys::fs::make_absolute(InputFile);
  Params.InputFilePath = InputFile;

  SmallString<0> Res;
  std::unique_ptr<ResourceFileWriter> Visitor;
  if (!Opts.IsDryRun) {
    Visitor = std::make_unique<ResourceFileWriter>(
        Params, std::make_unique<raw_svector_ostream>(Res));
    Visitor->AppendNull = Opts.AppendNull;
    ExitOnErr(NullResource().visit(Visitor.get()));
    ExitOnErr(LanguageResource(Opts.LangId & 0x3ff, Opts.LangId >> 10)
                  .visit(Visitor.get()));
  }

  RcDiagnostics Diag(Script.Text, Script.Lines, Src);
  // openrt RC-MESSAGES: the errors of rc.exe's parser and, in the same order,
  // of writing the statements.
  RcExeParser Parser(
      Script.Text,
      [&](StringRef Str) { return decodeRcString(Str, Params); }, Diag,
      Opts.LangId, /*Comments=*/!Opts.Preprocess);
  const char *Where = nullptr;
  while (auto Resource = Parser.next(Where)) {
    if (Opts.BeVerbose)
      Resource->log(outs());
    if (Opts.IsDryRun)
      continue;
    handleAllErrors(
        Resource->visit(Visitor.get()),
        [&](const RcMessageError &E) {
          if (E.Code == 1023) { // Reading a file.
            outs() << "RC : fatal error RW1023: " << E.Text << "\n";
            outs().flush();
            exit(1);
          }
          Diag.error(Where, E.Code, E.Text);
          // A file of an image that is none ends the run.
          if (E.Code == 2169 || E.Code == 2170 || E.Code == 2175 ||
              E.Code == 2176)
            Diag.exitWithErrors();
        },
        [&](const ErrorInfoBase &E) { Diag.error(Where, 0, E.message()); });
  }
  if (Diag.errors())
    Diag.exitWithErrors();
  if (Opts.IsDryRun)
    return;

  ExitOnErr(Visitor->dumpFontDir());
  // STRINGTABLE resources come at the very end.
  ExitOnErr(Visitor->dumpAllStringTables());
  Visitor.reset();
  Output.commit(Res);
}

void doCvtres(std::string Src, std::string Dest, std::string TargetTriple) {
  object::WindowsResourceParser Parser;

  ErrorOr<std::unique_ptr<MemoryBuffer>> BufferOrErr =
      MemoryBuffer::getFile(Src, /*IsText=*/true);
  if (!BufferOrErr)
    fatalError("Error opening file '" + Twine(Src) +
               "': " + BufferOrErr.getError().message());
  std::unique_ptr<MemoryBuffer> &Buffer = BufferOrErr.get();
  std::unique_ptr<object::WindowsResource> Binary =
      ExitOnErr(object::WindowsResource::createWindowsResource(
          Buffer->getMemBufferRef()));

  std::vector<std::string> Duplicates;
  ExitOnErr(Parser.parse(Binary.get(), Duplicates));
  for (const auto &DupeDiag : Duplicates)
    fatalError("Duplicate resources: " + DupeDiag);

  Triple T(TargetTriple);
  COFF::MachineTypes MachineType;
  switch (T.getArch()) {
  case Triple::x86:
    MachineType = COFF::IMAGE_FILE_MACHINE_I386;
    break;
  case Triple::x86_64:
    MachineType = COFF::IMAGE_FILE_MACHINE_AMD64;
    break;
  case Triple::arm:
  case Triple::thumb:
    MachineType = COFF::IMAGE_FILE_MACHINE_ARMNT;
    break;
  case Triple::aarch64:
    if (T.isWindowsArm64EC())
      MachineType = COFF::IMAGE_FILE_MACHINE_ARM64EC;
    else
      MachineType = COFF::IMAGE_FILE_MACHINE_ARM64;
    break;
  case Triple::mipsel:
    MachineType = COFF::IMAGE_FILE_MACHINE_R4000;
    break;
  default:
    fatalError("Unsupported architecture in target '" + Twine(TargetTriple) +
               "'");
  }

  std::unique_ptr<MemoryBuffer> OutputBuffer =
      ExitOnErr(object::writeWindowsResourceCOFF(MachineType, Parser,
                                                 /*DateTimeStamp*/ 0));
  std::unique_ptr<FileOutputBuffer> FileBuffer =
      ExitOnErr(FileOutputBuffer::create(Dest, OutputBuffer->getBufferSize()));
  std::copy(OutputBuffer->getBufferStart(), OutputBuffer->getBufferEnd(),
            FileBuffer->getBufferStart());
  ExitOnErr(FileBuffer->commit());
}

} // anonymous namespace

int llvm_rc_main(int Argc, char **Argv, const llvm::ToolContext &) {
  ExitOnErr.setBanner("llvm-rc: ");

  char **DashDash = std::find_if(Argv + 1, Argv + Argc,
                                 [](StringRef Str) { return Str == "--"; });
  ArrayRef<const char *> ArgsArr = ArrayRef(Argv + 1, DashDash);
  ArrayRef<const char *> FileArgsArr;
  if (DashDash != Argv + Argc)
    FileArgsArr = ArrayRef(DashDash + 1, Argv + Argc);

  RcOptions Opts = getOptions(Argv[0], ArgsArr, FileArgsArr);

  std::string ResFile = Opts.OutputFile;
  if (Opts.InputFormat == Rc) {
    if (Opts.OutputFormat == Coff) {
      ResFile = createTempFile("rc", "res");
      TempResFile.setFile(ResFile);
    }
    if (Opts.IsWindres)
      doWindres(Opts.InputFile, ResFile, Opts, Argv[0]);
    else
      doRc(Opts.InputFile, ResFile, Opts);
  } else {
    ResFile = Opts.InputFile;
  }
  if (Opts.OutputFormat == Coff) {
    doCvtres(ResFile, Opts.OutputFile, Opts.Triple);
  }

  return 0;
}
