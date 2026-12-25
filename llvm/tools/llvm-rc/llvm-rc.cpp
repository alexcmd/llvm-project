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

#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Object/WindowsResource.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/LLVMDriver.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/PrettyStackTrace.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Signals.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include "llvm/WindowsDriver/MSVCPaths.h"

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
#ifdef _WIN32
    // A stream of the current directory ("/fo:x").
    if (File.starts_with(":")) {
      int FD;
      if (sys::fs::openFileForWrite(Path, FD, sys::fs::CD_OpenAlways))
        cannotCreate();
      (void)sys::Process::SafelyCloseFileDescriptor(FD);
      return;
    }
#endif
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
    // A link to nothing: the file is created. (On Windows it has the type of
    // what it is for.)
    if ((Status.type() == sys::fs::file_type::symlink_file ||
         sys::fs::is_regular_file(Status)) &&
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
    if (CollectInputs) {
      Inputs.push_back(File.str());
      return;
    }
    if (!Existing || fileIdentity(File) != Existing)
      return;
    RemoveOnExit = false;
    outs() << "fatal error : output file " << Path << " is also an input\n";
    outs().flush();
    exit(1);
  }

  /// For an output that is opened after the inputs: checkInput only keeps them
  /// for checkInputs.
  void collectInputs() { CollectInputs = true; }
  void checkInputs() {
    CollectInputs = false;
    for (const std::string &File : Inputs)
      checkInput(File);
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
  std::vector<std::string> Inputs;
  bool RemoveOnExit = false, CollectInputs = false;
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
  // The "@file" that were read, but the one that is also named as the output.
  std::vector<std::string> ResponseFiles;

  std::string InputFile;
  Format InputFormat = Rc;
  std::string OutputFile;
  // The rc mode: the output as /fo names it, or after the script (for /v).
  std::string OutputName;
  Format OutputFormat = Res;

  bool IsWindres = false;
  bool BeVerbose = false;
  WriterParams Params;
  bool AppendNull = false;
  // /sl: the longest string in percent of 8193 characters; 0: 4097 characters.
  unsigned MaxStringPercent = 0;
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
// the rest of the argument or the next one; the first argument that is no
// option is the script and the last argument. The first "@file" where an option
// could be has more arguments (another one is skipped); the script may be in it
// too, then there is none, or another one that counts, on the command line.
// Every option becomes an argument of its own (with its value in another one);
// the options that only llvm-rc has stay as they are.
namespace {
class RcOptionSplitter {
public:
  RcOptionSplitter(StringSaver &Saver, SmallVectorImpl<const char *> &Out)
      : Saver(Saver), Out(Out) {}

  /// Reads the options in front; the number of their arguments.
  size_t run(ArrayRef<const char *> Args, bool IsOfFile = false);
  /// The arguments of "@file" after its options; one is the script.
  ArrayRef<const char *> restOfFile() const { return FileRest; }

  /// "/?"
  bool IsHelp = false;
  std::vector<std::string> ResponseFiles;
  /// The last argument, which should be the script; empty if there is none.
  std::string Script;

  /// rc.exe: an error in the options; the output that /fo named before it
  /// (rc.exe has created it) is removed, but not if it is an input.
  [[noreturn]] void fatal(unsigned Code, const Twine &Text);

private:
  void add(StringRef S) { Out.push_back(Saver.save(S).data()); }
  void readFile(StringRef Name);
  // An argument; the value of the last option in it may be the next one.
  void split(StringRef Arg, ArrayRef<const char *> Rest, size_t &Used);
  // rc.exe checks a value where it comes.
  void checkCodePage(StringRef Value);
  void checkStringLimit(StringRef Value);
  [[noreturn]] void fatalUtf8Only();

  StringSaver &Saver;
  SmallVectorImpl<const char *> &Out;
  std::vector<const char *> FileWords;
  ArrayRef<const char *> FileRest;
  bool HasFile = false, HasNoLogo = false;
  bool HasUtf8Only = false, HasCodePage = false;
};
} // namespace

void RcOptionSplitter::readFile(StringRef Name) {
  auto File = MemoryBuffer::getFile(Name, /*IsText=*/false,
                                    /*RequiresNullTerminator=*/false);
  if (!File || sys::fs::is_directory(Name))
    fatal(1110, "could not open " + Name);
  ResponseFiles.push_back(Name.str());
  // Words, in the ANSI code page. A quote keeps white space in its line in a
  // word and is part of it. Control-Z ends the file.
  StringRef Bytes = (*File)->getBuffer().take_until(
      [](char C) { return C == 0 || C == '\x1a'; });
  std::string Text;
  if (!decodeToUtf8(0, Bytes, Text))
    Text = Bytes.str();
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
    FileWords.push_back(Saver.save(Rest.take_front(I)).data());
    Rest = Rest.drop_front(I);
  }
  if (FileWords.empty())
    fatal(1107, "invalid usage; use RC /? for Help");
  FileRest = ArrayRef(FileWords).drop_front(run(FileWords, /*IsOfFile=*/true));
}

void RcOptionSplitter::fatal(unsigned Code, const Twine &Text) {
  bool IsDryRun = false;
  StringRef Last;
  for (size_t I = 0; I != Out.size(); ++I) {
    StringRef A = Out[I];
    IsDryRun |= A.drop_front().equals_insensitive("dry-run");
    if (A.drop_front().equals_insensitive("fo") && I + 1 != Out.size())
      Last = Out[++I];
  }
  auto IsInput = [&](const std::string &File) {
    return File == Last || sys::fs::equivalent(File, Last);
  };
  const bool IsScript =
      !Script.empty() &&
      (IsInput(Script) || (!FileWords.empty() && IsInput(FileWords.back())));
  if (!Last.empty() && !IsDryRun && !IsScript &&
      llvm::none_of(ResponseFiles, IsInput))
    Output.removeOld(Last);
  rcFatal(Code, Text);
}

void RcOptionSplitter::fatalUtf8Only() {
  fatal(1236, "Invalid option - a code page cannot be specified in "
              "UTF-8-only mode.");
}

// openrt RC-CODEPAGE-OPTION: the code pages /c takes, as rc.exe: 1252, 65001
// and the other Windows pages (observed: /c1251, /c932, /c437 build; /c0 is
// RC1205, /c1200 and /c12345 are RC1206). The multi-byte pages exist only on a
// Windows host.
void RcOptionSplitter::checkCodePage(StringRef Value) {
  // What is after the number is not looked at.
  Value = Value.ltrim();
  int CodePage = 0;
  if (Value.consumeInteger(10, CodePage) || CodePage == 0)
    fatal(1205, "invalid code page");
  if (HasUtf8Only)
    fatalUtf8Only();
  if (CodePage == 1200 || !isValidCodePage(uint32_t(CodePage)))
    fatal(1206, "code page specified on command line not in registry");
  HasCodePage = true;
}

void RcOptionSplitter::checkStringLimit(StringRef Value) {
  unsigned Percent = 0;
  Value = Value.ltrim();
  if (Value.consumeInteger(10, Percent) || Percent < 1 || Percent > 100)
    fatal(1235, "invalid option - string length limit percentage should be "
                "between 1 and 100 inclusive");
}

size_t RcOptionSplitter::run(ArrayRef<const char *> Args, bool IsOfFile) {
  size_t I = 0;
  while (I != Args.size() && !IsHelp) {
    StringRef Arg = Args[I];
    if (Arg.starts_with("@")) {
      ++I;
      if (!HasFile) {
        HasFile = true;
        readFile(Arg.drop_front());
      }
      continue;
    }
    StringRef Name = Arg.drop_front(!Arg.empty());
    if (!Arg.starts_with("-") && !Arg.starts_with("/"))
      break;
#ifndef _WIN32
    // A path.
    if (Arg[0] == '/' && sys::fs::exists(Arg))
      break;
#endif
    ++I;
    if (Name.equals_insensitive("no-preprocess") ||
        Name.equals_insensitive("dry-run") || Name == "###" ||
        (!HasNoLogo && Name.equals_insensitive("nologo"))) {
      HasNoLogo |= Name.equals_insensitive("nologo");
      add(Arg);
      continue;
    }
    split(Arg, Args.drop_front(I), I);
  }
  return I;
}

void RcOptionSplitter::split(StringRef Arg, ArrayRef<const char *> Rest,
                             size_t &Used) {
  StringRef Name = Arg.drop_front();
  // How an option that is not the first one in the argument is called.
  std::string Prefix = Arg.take_front(1).str();
  auto Invalid = [&]() {
    fatal(1106, "invalid option: " + Twine(Prefix) + Name);
  };
  if (Name.empty())
    Invalid();
  while (!Name.empty()) {
    char C = toLower(Name[0]);
    if (C == '?' || C == 'h') {
      IsHelp = true;
      return;
    }
    // (/a and /t are for tools that are gone.)
    if (StringRef("arvxwynpt8").contains(C)) {
      if (C != 'a')
        add(("/" + Twine(C)).str());
      HasUtf8Only |= C == '8';
      if (C == '8' && HasCodePage)
        fatalUtf8Only();
      Name = Name.drop_front();
      // "/tp:..."
      if (C == 't')
        return;
      Prefix = "-";
      continue;
    }
    size_t Length = 1;
    if (Name.starts_with_insensitive("fo") ||
        Name.starts_with_insensitive("fm") ||
        Name.starts_with_insensitive("ln") ||
        Name.starts_with_insensitive("sl") ||
        Name.starts_with_insensitive("g2") ||
        Name.starts_with_insensitive("gn"))
      Length = 2;
    else if (C == 'f')
      fatal(1103, "invalid option, " + Twine(Prefix) + Name);
    else if (!StringRef("dulicqgsz").contains(C))
      Invalid();
    StringRef Value = Name.drop_front(Length);
    if (C == 's' && Length == 1 && !Value.empty()) {
      outs() << "warning RC1106: invalid option: " << Prefix << Name
             << " will be ignored.\n";
      return;
    }
    if (Value.empty() || C == 'q') {
      // rc.exe's message for a missing value.
      if (Rest.empty()) {
        if (Length == 2 && C == 'f')
          fatal(1101, "no resource binary filename specified.");
        if (C == 'l' || C == 'g')
          fatal(1202, "invalid option - missing default language ID after /l");
        if (C == 'i')
          fatal(1201, "invalid option; missing include path after /i");
        if (C == 'c')
          fatal(1204, "invalid switch; missing code page after /c");
        if (C == 'z')
          fatal(1211, "invalid option - missing argument after /z");
        if (Length == 2 && C == 's')
          fatal(1234, "invalid option - missing argument after /sl");
        fatal(1107, "invalid usage; use RC /? for Help");
      }
      Value = Rest[0];
      ++Used;
    }
    if (C == 'z')
      fatal(1212, "invalid option - /z argument missing substitute font name");
    if (C == 's' && Length == 1)
      return;
    // /g and /g2 take a language ID and /gn a name; nothing is done with it.
    if (Length == 2 && toLower(Name[1]) == 'n') {
      if (languageOfLocale(Value) == 0)
        fatal(1203, "invalid language ID or language name specified.");
      if (C == 'g')
        return;
    } else if (C == 'l' || C == 'g') {
      StringRef Val = Value.ltrim();
      if (!Val.consume_front("-"))
        Val.consume_front("+");
      Val.consume_front_insensitive("0x");
      if (Val.take_while(isHexDigit).empty())
        fatal(1203, "invalid language ID or language name specified.");
      if (C == 'g')
        return;
    } else if (C == 'c') {
      checkCodePage(Value);
    } else if (C == 's') {
      checkStringLimit(Value);
    }
    add(("/" + Name.take_front(Length)).str());
    add(Value);
    return;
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
  RcOptionSplitter Splitter(Saver, Args);
  Splitter.Script =
      InputArgsArray.empty() ? ArgsArr.back() : InputArgsArray.back();
  SmallVector<const char *, 4> Rest(ArgsArr.drop_front(Splitter.run(ArgsArr)));
  llvm::append_range(Rest, InputArgsArray);
  RcOptTable T;
  RcOptions Opts;
  unsigned MAI, MAC;
  opt::InputArgList InputArgs = T.ParseArgs(Args, MAI, MAC);

  if (Splitter.IsHelp) {
    T.printHelp(outs(), "llvm-rc [options] file...", "LLVM Resource Converter",
                false);
    exit(0);
  }

  if (Rest.size() != 1)
    Rest.assign(Splitter.restOfFile().begin(), Splitter.restOfFile().end());
  if (Rest.size() != 1) {
    Splitter.Script.clear();
    Splitter.fatal(1107, "invalid usage; use RC /? for Help");
  }
  // (No name is one.)
  std::string Script = *Rest[0] ? Rest[0] : ".RC";

  // A response file is an input too; it is only overwritten, as rc.exe does,
  // when it is named as the output just like it is named there.
  std::string LastOutput = InputArgs.getLastArgValue(OPT_fileout).str();
  llvm::copy_if(Splitter.ResponseFiles, std::back_inserter(Opts.ResponseFiles),
                [&](const std::string &F) { return F != LastOutput; });

  Opts.PrintCmdAndExit = InputArgs.hasArg(OPT__HASH_HASH_HASH);
  Opts.Defines = InputArgs.getAllArgValues(OPT_define);
  Opts.Undefines = InputArgs.getAllArgValues(OPT_undef);

  // rc.exe looks for a script without an extension with this one.
  Opts.InputFile = Script;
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
  Opts.Utf8Only = InputArgs.hasArg(OPT_utf8);
  // (RcOptionSplitter has checked the values.)
  if (const opt::Arg *A = InputArgs.getLastArg(OPT_codepage))
    StringRef(A->getValue()).ltrim().consumeInteger(10, Opts.Params.CodePage);
  Opts.IsDryRun = InputArgs.hasArg(OPT_dry_run);
  if (!Opts.IsDryRun) {
    // The last one counts.
    Opts.OutputFile = InputArgs.getLastArgValue(OPT_fileout).str();
    Opts.OutputName = Opts.OutputFile;
    if (Opts.OutputName.empty()) {
      SmallString<128> Name(Opts.InputFile);
      llvm::sys::path::replace_extension(Name, "res");
      Opts.OutputName = std::string(Name);
    }
    if (Opts.OutputFile.empty()) {
      SmallString<128> OutputFile(Opts.InputFile);
      llvm::sys::fs::make_absolute(OutputFile);
      llvm::sys::path::replace_extension(OutputFile, "res");
      Opts.OutputFile = std::string(OutputFile);
    }
  }
  if (const opt::Arg *A = InputArgs.getLastArg(OPT_sl))
    StringRef(A->getValue()).ltrim().consumeInteger(10, Opts.MaxStringPercent);
  Opts.AppendNull = InputArgs.hasArg(OPT_add_null);
  if (const opt::Arg *A = InputArgs.getLastArg(OPT_lang_id, OPT_lang_name)) {
    StringRef Val = A->getValue();
    if (A->getOption().matches(OPT_lang_name)) {
      Opts.LangId = languageOfLocale(Val);
    } else {
      // (A number in front; its low 16 bits.)
      Val = Val.ltrim();
      bool IsNegative = Val.consume_front("-");
      if (!IsNegative)
        Val.consume_front("+");
      Val.consume_front_insensitive("0x");
      Opts.LangId = 0;
      for (char C : Val.take_while(isHexDigit))
        Opts.LangId = (Opts.LangId << 4 | hexDigitValue(C)) & 0xFFFF;
      if (IsNegative)
        Opts.LangId = -Opts.LangId & 0xFFFF;
    }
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

// openrt RC-OVERLAY: in an openrt root (see findOpenRTLayout) the headers of
// the runtime have names of their own; the overlay that manifest.json names
// gives them the ones that scripts and SDK headers use, in a virtual directory
// (see VFS-OVERLAY-AUTOLOAD of the clang driver).
//
// The rule: the overlay belongs to the root's include directory (the directory
// of the overlay file). clang-cl uses that directory itself (the layout), so it
// always adds the overlay; rc.exe has no headers of its own, and llvm-rc reads
// the root's headers only where /i or %INCLUDE% name that directory. So the
// virtual directory goes right before it, and only then: with /x only where /i
// names it (/x drops %INCLUDE%), not with no %INCLUDE%, not with an %INCLUDE%
// of other headers (a Visual Studio prompt keeps its own sal.h), not for an
// entry that ends in a space (rc.exe finds nothing there); nor are its paths
// mapped then. With it comes the resource directory of clang-cl,
// for what the CRT headers include and the root does not have (intrin.h);
// last, not first as for clang-cl, since its other headers stand in front of
// the CRT's with #include_next.
class HeaderOverlay {
public:
  explicit HeaderOverlay(const char *Argv0) {
    // This just needs to be some symbol in the binary.
    void *P = (void *)(intptr_t)createTempFile;
    std::string Exe = sys::fs::getMainExecutable(Argv0, P);
    auto Real = vfs::getRealFileSystem();
    std::optional<OpenRTLayout> L =
        findOpenRTLayout(*Real, sys::path::parent_path(Exe));
    if (!L || L->VFSOverlay.empty() || L->VFSPrefix.empty() ||
        !sys::fs::exists(L->VFSOverlay))
      return;
    File = L->VFSOverlay;
    Dir = L->VFSPrefix;
    Prefix = normalize(Dir);
    if (Prefix.back() != '/')
      Prefix += '/';
    // As the clang driver's resource directory.
    SmallString<256> Res(L->Root);
    sys::path::append(Res, "lib", "clang", Twine(LLVM_VERSION_MAJOR),
                      "include");
    if (sys::fs::is_directory(Res))
      Resource = std::string(Res);
  }

  /// Adds the virtual directory right before the directory of the overlay,
  /// and the resource directory at the end; see the rule above.
  void addTo(std::vector<std::string> &Dirs) {
    if (Dir.empty())
      return;
    StringRef Own = sys::path::parent_path(File);
    auto It = llvm::find_if(Dirs, [&](const std::string &D) {
      return !StringRef(D).rtrim("/\\").ends_with(" ") &&
             sys::fs::equivalent(D, Own);
    });
    if (It == Dirs.end())
      return;
    Dirs.insert(It, Dir);
    if (!Resource.empty())
      Dirs.push_back(Resource);
    Applied = true;
  }

  std::string fileOf(StringRef Path) {
    if (!Applied || Path.size() < Prefix.size())
      return "";
    std::string Name = normalize(Path);
#ifdef _WIN32
    bool IsIn = StringRef(Name).starts_with_insensitive(Prefix);
#else
    bool IsIn = StringRef(Name).starts_with(Prefix);
#endif
    if (!IsIn)
      return "";
    if (!FS) {
      auto Real = vfs::getRealFileSystem();
      if (auto Buf = Real->getBufferForFile(File))
        FS = vfs::getVFSFromYAML(std::move(*Buf), /*DiagHandler=*/nullptr, File,
                                 /*DiagContext=*/nullptr, Real);
      if (!FS)
        fatalError("llvm-rc: " + File + " is not a valid header overlay");
    }
    SmallString<256> Found;
    if (FS->getRealPath(Prefix + StringRef(Name).drop_front(Prefix.size()),
                        Found))
      return "";
    return std::string(Found);
  }

private:
  static std::string normalize(StringRef Path) {
    SmallString<256> P(Path);
    std::replace(P.begin(), P.end(), '\\', '/');
    sys::path::remove_dots(P, /*remove_dot_dot=*/true, sys::path::Style::posix);
    return std::string(P);
  }

  std::string File, Dir, Prefix, Resource;
  bool Applied = false;
  IntrusiveRefCntPtr<vfs::FileSystem> FS;
};

// /v: a line for each resource written since Shown, as rc.exe's.
static void showWritten(StringRef Res, size_t &Shown) {
  static const char *const Names[] = {
      nullptr,       "CURSOR",      "BITMAP",       "ICON",
      "MENU",        "DIALOG",      "STRING",       "FONTDIR",
      "FONT",        "ACCELERATOR", "RCDATA",       "MESSAGETABLE",
      "GROUP_CURSOR", nullptr,      "GROUP_ICON",   nullptr,
      "VERSION",     "DIALOGEX",    nullptr,        "PLUGPLAY",
      "VXD",         "ANICURSOR",   "ANIICON"};
  auto Word = [&](size_t At) { return support::endian::read16le(Res.data() + At); };
  // A name or an ID; the offset after it.
  auto NameAt = [&](size_t &At, bool IsType) {
    std::string Text;
    if (Word(At) == 0xFFFF) {
      unsigned Id = Word(At + 2);
      At += 4;
      if (IsType && Id < std::size(Names) && Names[Id])
        return std::string(Names[Id]);
      return std::to_string(Id);
    }
    SmallVector<UTF16, 16> Units;
    for (; Word(At); At += 2)
      Units.push_back(Word(At));
    At += 2;
    convertUTF16ToUTF8String(Units, Text);
    return Text;
  };
  while (Shown + 32 <= Res.size()) {
    uint32_t DataSize = support::endian::read32le(Res.data() + Shown);
    uint32_t HeaderSize = support::endian::read32le(Res.data() + Shown + 4);
    // (One that is not written to the end yet.)
    if (HeaderSize < 32 || Shown + HeaderSize + DataSize > Res.size())
      break;
    size_t At = Shown + 8;
    std::string Type = NameAt(At, /*IsType=*/true);
    std::string Name = NameAt(At, /*IsType=*/false);
    At = alignTo(At, 4) + 6;
    unsigned Lang = Word(At);
    outs() << "\nWriting " << Type << ":" << Name << ",\tlang:0x"
           << utohexstr(Lang, /*LowerCase=*/true) << ",\tsize " << DataSize;
    Shown += alignTo(HeaderSize + DataSize, 4);
  }
  outs().flush();
}

// The rc mode: what rc.exe accepts, its messages and its output.
void doRc(std::string Src, std::string Dest, RcOptions &Opts,
          const char *Argv0) {
  if (Opts.PrintCmdAndExit) // There are no commands.
    exit(0);
  // openrt RC-VERBOSE: /v as rc.exe: the code page and the output, the script,
  // then "." for each statement and a line for each resource it writes. With
  // -no-preprocess (llvm-rc's own) it shows llvm-rc's tokens and statements.
  bool IsRcVerbose = Opts.BeVerbose && Opts.Preprocess;
  bool IsDump = Opts.BeVerbose && !Opts.Preprocess;
  if (IsRcVerbose)
    outs() << "Using codepage " << Opts.Params.CodePage << " as default\n"
           << "Creating " << Opts.OutputName << "\n";
  if (Opts.OnlyPreprocess)
    Output.collectInputs();
  else if (!Opts.IsDryRun)
    Output.open(Dest);
  for (const std::string &Name : Opts.ResponseFiles)
    Output.checkInput(Name);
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

  HeaderOverlay Overlay(Argv0);
  Overlay.addTo(PP.IncludeDirs);
  auto OverlayFile = [&](StringRef Path) { return Overlay.fileOf(Path); };
  PP.OverlayFile = OverlayFile;

  // /p: as rc.exe, UTF-16, in the current directory. (Not over an input, which
  // rc.exe does.)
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
    Output.checkInputs();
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
  if (IsRcVerbose)
    outs() << "\n" << Src;
  if (IsDump) {
    // The parser of the rc mode reads tokens as it goes; this is for show.
    auto TokensOrErr = tokenizeRC(Script.Text, /*IsWindres=*/false);
    if (TokensOrErr)
      printTokens(*TokensOrErr);
    else
      consumeError(TokensOrErr.takeError());
  }
  Params.RcMode = true;
  Params.OnRead = OnRead;
  Params.ScriptBegin = Script.Text.data();
  Params.ScriptEnd = Script.Text.data() + Script.Text.size();
  // openrt RC-PRAGMA-CODEPAGE: see readPreprocessed.
  for (const auto &[Offset, CP] : Script.CodePages)
    Params.CodePageChanges.emplace_back(Script.Text.data() + Offset, CP);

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
  if (Opts.MaxStringPercent)
    Parser.setMaxString(8193 * Opts.MaxStringPercent / 100);
  const char *Where = nullptr;
  size_t Shown = Res.size();
  while (auto Resource = Parser.next(Where)) {
    if (IsDump)
      Resource->log(outs());
    // (Not for a statement that only sets something for those after it.)
    std::string Kind = Resource->getResourceTypeName().str();
    if (IsRcVerbose && Kind != "LANGUAGE" && Kind != "VERSION" &&
        Kind != "CHARACTERISTICS") {
      outs() << ".";
      outs().flush();
    }
    if (Opts.IsDryRun)
      continue;
    auto ShowWritten = make_scope_exit([&] {
      if (IsRcVerbose)
        showWritten(Res, Shown);
    });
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
          if (E.Code == 2169 || E.Code == 2170 || E.Code == 2173 ||
              E.Code == 2175 || E.Code == 2176)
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
  if (IsRcVerbose) {
    showWritten(Res, Shown);
    outs() << "\n";
  }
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

// rc.exe does not expand wildcards.
void useRawArguments(SmallVectorImpl<const char *> &Args,
                     BumpPtrAllocator &Alloc, const ToolContext &TC) {
  std::string Line = windowsCommandLine();
  if (StringRef(Line).find_first_of("*?") == StringRef::npos)
    return;
  StringSaver Saver(Alloc);
  SmallVector<const char *, 32> Raw;
  cl::TokenizeWindowsCommandLineFull(Line, Saver, Raw, /*MarkEOLs=*/false);
  // The program, and in the llvm driver the name of the tool.
  size_t Skip = TC.NeedsPrependArg ? 2 : 1;
  if (Raw.size() >= Skip)
    Args.assign(Raw.begin() + Skip, Raw.end());
}

} // anonymous namespace

int llvm_rc_main(int Argc, char **Argv, const llvm::ToolContext &TC) {
  ExitOnErr.setBanner("llvm-rc: ");

  BumpPtrAllocator Alloc;
  SmallVector<const char *, 32> Args(ArrayRef(Argv + 1, Argv + Argc));
  if (!isWindres(Argv[0]).first)
    useRawArguments(Args, Alloc, TC);
  const auto *DashDash =
      llvm::find_if(Args, [](StringRef Str) { return Str == "--"; });
  ArrayRef<const char *> ArgsArr = ArrayRef(Args.begin(), DashDash);
  ArrayRef<const char *> FileArgsArr;
  if (DashDash != Args.end())
    FileArgsArr = ArrayRef(DashDash + 1, Args.end());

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
      doRc(Opts.InputFile, ResFile, Opts, Argv[0]);
  } else {
    ResFile = Opts.InputFile;
  }
  if (Opts.OutputFormat == Coff) {
    doCvtres(ResFile, Opts.OutputFile, Opts.Triple);
  }

  return 0;
}
