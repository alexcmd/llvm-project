//===--- TextDiagnosticPrinter.cpp - Diagnostic Printer -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This diagnostic client prints out their diagnostic messages.
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "clang/Basic/CLWarnings.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/CLDiagnosticCode.h"
#include "clang/Frontend/TextDiagnostic.h"
#include "clang/Lex/LexDiagnostic.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <cstring>
using namespace clang;

TextDiagnosticPrinter::TextDiagnosticPrinter(raw_ostream &os,
                                             DiagnosticOptions &DiagOpts,
                                             bool _OwnsOutputStream)
    : OS(os), DiagOpts(DiagOpts), OwnsOutputStream(_OwnsOutputStream) {}

TextDiagnosticPrinter::~TextDiagnosticPrinter() {
  if (OwnsOutputStream)
    delete &OS;
}

void TextDiagnosticPrinter::BeginSourceFile(const LangOptions &LO,
                                            const Preprocessor *PP) {
  LangOpts = &LO;
  // Build the TextDiagnostic utility.
  TextDiag.reset(new TextDiagnostic(OS, LO, DiagOpts, PP));
}

void TextDiagnosticPrinter::EndSourceFile() {
  LangOpts = nullptr;
  TextDiag.reset();
}

/// Print any diagnostic option information to a raw_ostream.
///
/// This implements all of the logic for adding diagnostic options to a message
/// (via OS). Each relevant option is comma separated and all are enclosed in
/// the standard bracketing: " [...]".
static void printDiagnosticOptions(raw_ostream &OS,
                                   DiagnosticsEngine::Level Level,
                                   const Diagnostic &Info,
                                   const DiagnosticOptions &DiagOpts) {
  bool Started = false;
  if (DiagOpts.ShowOptionNames) {
    // Handle special cases for non-warnings early.
    if (Info.getID() == diag::fatal_too_many_errors) {
      OS << " [-ferror-limit=]";
      return;
    }

    // The code below is somewhat fragile because we are essentially trying to
    // report to the user what happened by inferring what the diagnostic engine
    // did. Eventually it might make more sense to have the diagnostic engine
    // include some "why" information in the diagnostic.

    // If this is a warning which has been mapped to an error by the user (as
    // inferred by checking whether the default mapping is to an error) then
    // flag it as such. Note that diagnostics could also have been mapped by a
    // pragma, but we don't currently have a way to distinguish this.
    if (Level == DiagnosticsEngine::Error &&
        Info.getDiags()->getDiagnosticIDs()->isWarningOrExtension(
            Info.getID()) &&
        !Info.getDiags()->getDiagnosticIDs()->isDefaultMappingAsError(
            Info.getID())) {
      OS << " [-Werror";
      Started = true;
    }

    StringRef Opt =
        Info.getDiags()->getDiagnosticIDs()->getWarningOptionForDiag(
            Info.getID());
    if (!Opt.empty()) {
      OS << (Started ? "," : " [")
         << (Level == DiagnosticsEngine::Remark ? "-R" : "-W") << Opt;
      StringRef OptValue = Info.getFlagValue();
      if (!OptValue.empty())
        OS << "=" << OptValue;
      Started = true;
    }
  }

  // If the user wants to see category information, include it too.
  if (DiagOpts.ShowCategories) {
    unsigned DiagCategory =
      DiagnosticIDs::getCategoryNumberForDiag(Info.getID());
    if (DiagCategory) {
      OS << (Started ? "," : " [");
      Started = true;
      if (DiagOpts.ShowCategories == 1)
        OS << DiagCategory;
      else {
        assert(DiagOpts.ShowCategories == 2 && "Invalid ShowCategories value");
        OS << DiagnosticIDs::getCategoryNameFromID(DiagCategory);
      }
    }
  }
  if (Started)
    OS << ']';
}

/// Whether \p Message is one of cl.exe's own ("D9025 : ...").
static bool isCLCommandLineMessage(StringRef Message) {
  return Message.size() > 8 && Message[0] == 'D' &&
         (Message[1] == '8' || Message[1] == '9') && llvm::isDigit(Message[2]) &&
         llvm::isDigit(Message[3]) && llvm::isDigit(Message[4]) &&
         Message.substr(5).starts_with(" : ");
}

/// Whether \p Message has a number of cl's compiler: "C5086: ...", or a whole
/// line of one of its passes, "c1xx: fatal error C1007: ...".
static bool isCLCompilerMessage(StringRef Message) {
  size_t Pos = Message.find("error C");
  if (Pos != StringRef::npos)
    Message = Message.drop_front(Pos + strlen("error "));
  return Message.size() > 5 && Message[0] == 'C' &&
         llvm::all_of(Message.substr(1, 4), llvm::isDigit) && Message[5] == ':';
}

/// CL-ANALYZE: a finding of /analyze as cl 14.51 prints it, on one line and
/// without the source: "<full path>(<line>) : warning C6011: <text>". One that
/// cl has no number for is "<full path>(<line>) : warning: <text>".
static void printCLAnalysisWarning(raw_ostream &OS, unsigned ID, bool IsError,
                                   const Diagnostic &Info) {
  const SourceManager &SM = Info.getSourceManager();
  PresumedLoc PLoc = SM.getPresumedLoc(SM.getExpansionLoc(Info.getLocation()));
  if (PLoc.isValid()) {
    SmallString<256> Path(PLoc.getFilename());
    SM.getFileManager().makeAbsolutePath(Path);
    llvm::sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
    llvm::sys::path::native(Path);
    OS << Path << '(' << PLoc.getLine() << ") : ";
  }
  OS << (IsError ? "error" : "warning");
  if (ID)
    OS << " C" << ID;
  OS << ": " << Info.getArgStdStr(0) << '\n';
  OS.flush();
}

/// The file name as cl prints it: the name it was found by, or the full path
/// with /FC.
static void printCLFilename(raw_ostream &OS, StringRef Filename,
                            const SourceManager &SM,
                            const DiagnosticOptions &DiagOpts) {
  SmallString<256> Path(Filename);
  if (DiagOpts.AbsolutePath &&
      SM.getFileManager().getOptionalFileRef(Filename)) {
    SM.getFileManager().makeAbsolutePath(Path);
    llvm::sys::path::native(Path);
    llvm::sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
  }
  OS << Path;
}

/// The two lines /diagnostics:caret adds: the source line as it is, and '^'
/// under the column. A tab of the line is a tab in the second one, too.
static void printCLCaret(raw_ostream &OS, SourceLocation Loc,
                         const SourceManager &SM) {
  auto [FID, Offset] = SM.getDecomposedLoc(Loc);
  bool Invalid = false;
  StringRef Buffer = SM.getBufferData(FID, &Invalid);
  if (Invalid || Offset > Buffer.size())
    return;
  size_t Begin = Buffer.take_front(Offset).find_last_of("\r\n");
  Begin = Begin == StringRef::npos ? 0 : Begin + 1;
  size_t End = std::min(Buffer.find_first_of("\r\n", Offset), Buffer.size());
  OS << Buffer.slice(Begin, End) << '\n';
  for (char C : Buffer.slice(Begin, Offset)) {
    if (C == '\t')
      OS << '\t';
    else if ((C & 0xC0) != 0x80) // one column for one UTF-8 character
      OS << ' ';
  }
  OS << "^\n";
}

/// -fms-cl-diagnostics: "file(line,column): error C2065: message". cl reports
/// what is in a macro at the place where the macro is used, and has no lines
/// for the includes and macros that lead there.
static void printCLDiagnostic(raw_ostream &OS, DiagnosticsEngine::Level Level,
                              unsigned Code, StringRef Message,
                              const Diagnostic &Info,
                              const DiagnosticOptions &DiagOpts) {
  SourceLocation Loc;
  if (Info.getLocation().isValid() && Info.hasSourceManager()) {
    const SourceManager &SM = Info.getSourceManager();
    Loc = SM.getExpansionLoc(Info.getLocation());
    PresumedLoc PLoc = SM.getPresumedLoc(Loc, DiagOpts.ShowPresumedLoc);
    if (PLoc.isValid() && DiagOpts.ShowLocation) {
      printCLFilename(OS, PLoc.getFilename(), SM, DiagOpts);
      OS << '(' << PLoc.getLine();
      if (DiagOpts.ShowColumn && PLoc.getColumn())
        OS << ',' << PLoc.getColumn();
      OS << "): ";
    }
  }

  if (DiagOpts.ShowLevel) {
    switch (Level) {
    case DiagnosticsEngine::Ignored:
      llvm_unreachable("Invalid diagnostic type");
    case DiagnosticsEngine::Note:
      OS << "note";
      break;
    case DiagnosticsEngine::Remark:
      OS << "remark";
      break;
    case DiagnosticsEngine::Warning:
      OS << "warning";
      break;
    case DiagnosticsEngine::Error:
    case DiagnosticsEngine::Fatal:
      // C1xxx are cl's fatal errors.
      if (Code ? Code >= 1000 && Code < 2000
               : Level == DiagnosticsEngine::Fatal)
        OS << "fatal ";
      OS << "error";
      break;
    }
    if (Code)
      OS << " C" << Code;
    OS << ": ";
  }
  OS << Message << '\n';

  if (DiagOpts.ShowCarets && Loc.isValid())
    printCLCaret(OS, Loc, Info.getSourceManager());
  OS.flush();
}

void TextDiagnosticPrinter::HandleDiagnostic(DiagnosticsEngine::Level Level,
                                             const Diagnostic &Info) {
  // Default implementation (Warnings/errors count).
  DiagnosticConsumer::HandleDiagnostic(Level, Info);

  // CL-PRAGMA-MESSAGE: cl 19.44 (observed) prints the text of a #pragma
  // message alone, to the standard output. If that carries the output of the
  // compiler (-o -), to the stream of the diagnostics.
  if (Info.getID() == diag::remark_cl_pragma_message) {
    StringRef Text = Info.getArgStdStr(0);
    if (&OS != &llvm::errs() || !DiagOpts.CLMessagesOnStdout) {
      OS << Text << '\n';
      OS.flush();
      return;
    }
    raw_ostream &Out = llvm::outs();
#ifdef _WIN32
    // The stream is binary.
    const char *EOL = "\r\n";
#else
    const char *EOL = "\n";
#endif
    while (true) {
      auto [Line, Rest] = Text.split('\n');
      Out << Line << EOL;
      if (Line.size() == Text.size())
        break;
      Text = Rest;
    }
    Out.flush();
    return;
  }

  if (std::optional<unsigned> ID = clAnalysisWarningID(Info.getID());
      ID && Info.getLocation().isValid() && Info.hasSourceManager()) {
    printCLAnalysisWarning(OS, *ID, Level >= DiagnosticsEngine::Error, Info);
    return;
  }

  SmallString<100> OutStr;
  // Not for the driver (Prefix): cl's name for its messages is below.
  if (DiagOpts.MSCLDiagnostics && Prefix.empty()) {
    const char *Text = nullptr;
    unsigned Code = 0;
    if (Level >= DiagnosticsEngine::Warning)
      Code = clDiagnosticCode(Info, LangOpts, Text);
    if (Text)
      Info.FormatDiagnostic(Text, Text + strlen(Text), OutStr);
    else
      Info.FormatDiagnostic(OutStr);
    // Without a number the option is the only way to name the diagnostic.
    if (!Code) {
      llvm::raw_svector_ostream OptionStream(OutStr);
      printDiagnosticOptions(OptionStream, Level, Info, DiagOpts);
    }
    printCLDiagnostic(OS, Level, Code, OutStr, Info, DiagOpts);
    return;
  }

  // Render the diagnostic message into a temporary buffer eagerly. We'll use
  // this later as we print out the diagnostic to the terminal.
  Info.FormatDiagnostic(OutStr);
  const size_t MessageSize = OutStr.size();

  // What the driver reports in place of cl's passes; cl does not name itself
  // there, and /WX and the name of a warning group are not shown either.
  if (!Prefix.empty() && !Info.getLocation().isValid() &&
      Level >= DiagnosticsEngine::Warning &&
      isCLCompilerMessage(OutStr.str())) {
    if (OutStr[0] == 'C')
      OS << (Level == DiagnosticsEngine::Warning ? "warning " : "error ");
    OS << OutStr << '\n';
    OS.flush();
    return;
  }

  llvm::raw_svector_ostream DiagMessageStream(OutStr);
  printDiagnosticOptions(DiagMessageStream, Level, Info, DiagOpts);

  // Keeps track of the starting position of the location
  // information (e.g., "foo.c:10:4:") that precedes the error
  // message. We use this information to determine how long the
  // file+line+column number prefix is.
  uint64_t StartOfLocationInfo = OS.tell();

  // CL-COMMAND-LINE-ERROR: "cl : Command line error D8003 : missing source
  // filename", "cl : Command line warning D9025 : ..." (cl 19.51).
  if (!Prefix.empty() && !Info.getLocation().isValid() &&
      Level >= DiagnosticsEngine::Warning &&
      isCLCommandLineMessage(DiagMessageStream.str())) {
    OS << Prefix << " : Command line "
       << (Level == DiagnosticsEngine::Warning ? "warning " : "error ")
       << DiagMessageStream.str().take_front(MessageSize) << '\n';
    OS.flush();
    return;
  }

  if (!Prefix.empty())
    OS << Prefix << ": ";

  // Use a dedicated, simpler path for diagnostics without a valid location.
  // This is important as if the location is missing, we may be emitting
  // diagnostics in a context that lacks language options, a source manager, or
  // other infrastructure necessary when emitting more rich diagnostics.
  if (!Info.getLocation().isValid()) {
    if (DiagOpts.ShowLevel)
      TextDiagnostic::printDiagnosticLevel(
          OS, Level, DiagOpts.showColors(OS.has_colors()));
    TextDiagnostic::printDiagnosticMessage(
        OS, /*IsSupplemental=*/Level == DiagnosticsEngine::Note,
        DiagMessageStream.str(), OS.tell() - StartOfLocationInfo,
        DiagOpts.MessageLength, DiagOpts.showColors(OS.has_colors()));
    OS.flush();
    return;
  }

  // Assert that the rest of our infrastructure is setup properly.
  assert(Info.hasSourceManager() &&
         "Unexpected diagnostic with no source manager");
  assert(TextDiag && "Unexpected diagnostic outside source file processing");

  TextDiag->emitDiagnostic(
      FullSourceLoc(Info.getLocation(), Info.getSourceManager()), Level,
      DiagMessageStream.str(), Info.getRanges(), Info.getFixItHints());

  OS.flush();
}
