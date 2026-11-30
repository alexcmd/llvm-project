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
#include "llvm/Support/Regex.h"
#include "llvm/Support/Signals.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/TextEncoding.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"

#include <algorithm>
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
static FileRemover TempPreparedFile;
static FileRemover TempPreprocMessages;
// openrt RC-OUTPUT-ON-ERROR: rc.exe leaves no output file when it fails
// (observed: an error in the script or a missing script removes an older
// .res of that name; a bad option leaves it).
static FileRemover OutputOnError;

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

// openrt RC-CODEPAGE-OPTION: the code pages /c takes, as rc.exe: 1252, 65001
// and the other Windows pages (observed: /c1251, /c932, /c437 build; /c0 is
// RC1205 "invalid code page", /c1200 and /c12345 are RC1206 "code page
// specified on command line not in registry"). The multi-byte pages exist
// only on a Windows host.
static void checkCodePageOption(int CodePage, bool RcMessages) {
  if (CodePage == CpWin1252 || CodePage == CpUtf8)
    return;
  if (CodePage <= 0) {
    if (RcMessages)
      rcFatal(1205, "invalid code page");
    fatalError("Invalid code page: " + Twine(CodePage));
  }
  if (!TextEncodingConverter::create(("." + Twine(CodePage)).str(), "UTF-8")) {
    if (RcMessages)
      rcFatal(1206, "code page specified on command line not in registry");
    fatalError("Code page " + Twine(CodePage) +
               " is not supported (not a code page of this system)");
  }
}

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

std::string getClangClTriple() {
  Triple T(sys::getDefaultTargetTriple());
  if (!isUsableArch(T.getArch()))
    T.setArch(getDefaultFallbackArch());
  T.setOS(Triple::Win32);
  T.setVendor(Triple::PC);
  T.setEnvironment(Triple::MSVC);
  T.setObjectFormat(Triple::COFF);
  return T.str();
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

// openrt RC-PREPROCESS-TEXT: what rc.exe's own preprocessor does with the
// text before clang sees it (observed, rc.exe /p): a lone carriage return is
// dropped, a tab goes to the next multiple of 8 columns (so a tab in a string,
// also one in a #define, is as many spaces as rc.exe makes), and a line break
// inside a string literal is kept as the byte 01 and a line splice, so clang
// -E gives the literal with its spacing (rc.exe: a space and a newline, see
// splitStringLines). The string ends follow the lead bytes of the code page
// (/c, then "#pragma code_page"), as tokenizeRC. "#line 1" keeps the file name
// and line numbers.
static std::string prepareSource(StringRef Src, StringRef Text, int CodePage,
                                 bool PagesChange) {
  std::string Out = "#line 1 \"";
  for (char C : Src) {
    if (C == '\\' || C == '"')
      Out.push_back('\\');
    Out.push_back(C);
  }
  Out += "\"\n";
  enum { Normal, InString, LineComment, BlockComment } State = Normal;
  bool LongString = false;
  int CP = CodePage;
  unsigned Col = 0;
  size_t LineStart = 0;
  bool InDirective = false;
  auto Lead = [&](unsigned V) {
    return V >= 0x80 && V <= 0xFF && rc::isCodePageLeadByte(CP, V);
  };
  // Appends one byte of the line (a tab as spaces).
  auto Put = [&](char C) {
    if (C == '\t') {
      unsigned N = 8 - Col % 8;
      Out.append(N, ' ');
      Col += N;
      return;
    }
    Out.push_back(C);
    if (!(CP == 65001 && ((unsigned char)C & 0xC0) == 0x80))
      ++Col;
  };
  size_t I = 0, N = Text.size();
  while (I < N) {
    char C = Text[I];
    if (C == '\r') {
      if (I + 1 < N && Text[I + 1] == '\n') {
        ++I;
        C = '\n';
      } else {
        ++I; // A lone carriage return is dropped.
        continue;
      }
    }
    if (C == '\n') {
      // (Not for the last line break of the file: the string is cut off.)
      if (State == InString && I + 1 < N)
        Out += "\x01\\";
      // rc.exe joins lines only in a directive or "//" comment: an empty
      // comment keeps clang from it elsewhere.
      if (StringRef(Out).ends_with("\\") && State != InString) {
        if (State == Normal && !InDirective)
          Out += "/**/";
      } else {
        if (State == LineComment)
          State = Normal;
        InDirective = false;
      }
      Out += "\n";
      ++I;
      Col = 0;
      LineStart = I;
      continue;
    }
    switch (State) {
    case LineComment:
      Put(C);
      ++I;
      continue;
    case BlockComment:
      if (C == '*' && I + 1 < N && Text[I + 1] == '/') {
        Put('*');
        Put('/');
        I += 2;
        State = Normal;
        continue;
      }
      Put(C);
      ++I;
      continue;
    case InString: {
      Put(C);
      ++I;
      auto TakeTrail = [&]() {
        if (I < N && Text[I] != '\r' && Text[I] != '\n')
          Put(Text[I++]);
      };
      if (C == '"') {
        if (I < N && Text[I] == '"') {
          Put(Text[I++]);
          continue;
        }
        State = Normal;
        continue;
      }
      if (C == '\\' && I < N) {
        unsigned V = 0;
        bool Numeric = false;
        if (Text[I] == 'x' || Text[I] == 'X') {
          Put(Text[I++]);
          for (unsigned K = LongString ? 4 : 2;
               K && I < N && isHexDigit(Text[I]); --K) {
            V = V * 16 + hexDigitValue(Text[I]);
            Put(Text[I++]);
          }
          Numeric = true;
        } else if (Text[I] >= '0' && Text[I] < '8') {
          for (unsigned K = LongString ? 7 : 3;
               K && I < N && Text[I] >= '0' && Text[I] < '8'; --K) {
            V = V * 8 + (Text[I] - '0');
            Put(Text[I++]);
          }
          Numeric = true;
        }
        if (Numeric && Lead(V))
          TakeTrail();
        continue;
      }
      if (Lead((unsigned char)C))
        TakeTrail();
      continue;
    }
    case Normal:
      break;
    }
    if (C == '/' && I + 1 < N && (Text[I + 1] == '/' || Text[I + 1] == '*')) {
      State = Text[I + 1] == '/' ? LineComment : BlockComment;
      Put(C);
      Put(Text[I + 1]);
      I += 2;
      continue;
    }
    if (C == '"') {
      LongString = I > LineStart && (Text[I - 1] == 'L' || Text[I - 1] == 'l');
      State = InString;
      Put(C);
      ++I;
      continue;
    }
    if (C == '#') {
      // "#pragma code_page(N)" at the start of a line changes the lead bytes.
      StringRef Before = Text.slice(LineStart, I);
      if (Before.trim().empty()) {
        InDirective = true;
        StringRef Rest = Text.substr(I + 1);
        Rest =
            Rest.take_until([](char Ch) { return Ch == '\r' || Ch == '\n'; });
        Rest = Rest.ltrim();
        if (Rest.consume_front("pragma")) {
          Rest = Rest.ltrim();
          if (Rest.consume_front("code_page")) {
            Rest = Rest.ltrim();
            if (Rest.consume_front("(")) {
              Rest = Rest.ltrim();
              int V = 0;
              if (!PagesChange)
                ;
              else if (Rest.starts_with_insensitive("default"))
                CP = CodePage;
              else if (!Rest.consumeInteger(10, V))
                CP = V;
            }
          }
        }
      }
    }
    Put(C);
    ++I;
  }
  return Out;
}

// openrt RC-UTF16-SOURCE: rc.exe reads a UTF-16 script, with a byte order mark
// or (its first character being ASCII) without one.
static std::optional<std::string> utf16ToUtf8(StringRef Text) {
  bool HasMark = Text.consume_front(StringRef("\xff\xfe", 2));
  if (HasMark ? !Text.contains('\0')
              : Text.size() < 2 || Text[0] == 0 || Text[1] != 0)
    return std::nullopt;
  SmallVector<UTF16, 0> Units;
  for (size_t I = 0; I + 1 < Text.size(); I += 2)
    Units.push_back((unsigned char)Text[I] | (unsigned char)Text[I + 1] << 8);
  std::string Out;
  if (!convertUTF16ToUTF8String(Units, Out))
    return std::nullopt;
  return Out;
}

// openrt RC-MESSAGES: the messages of clang's preprocessor, the ones rc.exe
// has too in its form ("file(line) : fatal error RC1015: ..."; the fatal ones
// end the run).
static void printPreprocessorMessages(StringRef Text) {
  SmallVector<StringRef, 32> Lines;
  Text.split(Lines, '\n');
  static const Regex Diag(
      "^(.*):([0-9]+):[0-9]+: (fatal error|error|warning|note): (.*)$");
  static const Regex NotFound("^'(.*)' file not found$");
  static const Regex Redefined("^('.*') macro redefined");
  bool Drop = false, Raw = false;
  std::string Includes;
  for (StringRef Line : Lines) {
    Line = Line.rtrim('\r');
    SmallVector<StringRef, 5> M, N;
    if (Line.starts_with("In file included from ")) {
      Includes += (Line + "\n").str();
      continue;
    }
    if (!Diag.match(Line, &M)) {
      // The text after a message; the count at the end.
      bool IsCount = Line.ends_with(" generated.");
      if (!Line.empty() && (IsCount ? Raw : !Drop))
        errs() << Line << "\n";
      continue;
    }
    std::string At = (M[1] + "(" + M[2] + ") : ").str();
    bool Fatal = false;
    Drop = true;
    if (M[3] == "fatal error" && NotFound.match(M[4], &N)) {
      outs() << At << "fatal error RC1015: cannot open include file '" << N[1]
             << "'.\n";
      Fatal = true;
    } else if (M[4] == "#endif without #if") {
      outs() << At << "fatal error RC1020: unexpected '#endif'\n";
      Fatal = true;
    } else if (Redefined.match(M[4], &N)) {
      outs() << At << "warning RC4005: " << N[1] << " : redefinition\n";
    } else if (M[4] != "previous definition is here") {
      Drop = false;
      Raw = true;
      errs() << Includes << Line << "\n";
    }
    Includes.clear();
    outs().flush();
    if (Fatal)
      exit(1);
  }
}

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
      StringRef OptionName =
          Opts.IsWindres ? "--no-preprocess" : "-no-preprocess";
      errs() << "Pass " << OptionName << " to disable preprocessing.\n";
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
  // openrt LLVM-RC-NO-VC-AUTODETECT: rc mode follows rc.exe (windres mode
  // targets mingw, whose driver does not look for Visual Studio).
  if (!Opts.Preprocessor && !Opts.IsWindres) {
    // rc.exe predefines RC_INVOKED and _WIN32 only: no _MSC_VER/_MSC_FULL_VER
    // (which the clang MSVC driver takes from an autodetected cl.exe, so it
    // varied with the host's Visual Studio), no _WIN64, _M_X64/_M_AMD64,
    // _MSC_EXTENSIONS or __clang__.
    Args.push_back("-undef");
    Args.push_back("-D_WIN32");
    // openrt RC-MESSAGES: rc.exe has no warning for a string literal over
    // lines, a quote in a comment, the case of a file name...
    Args.push_back("-Wno-everything");
    Args.push_back("-Wmacro-redefined");
    Args.push_back("-W#warnings");
    // rc.exe searches only the .rc file's directory, /I and %INCLUDE%. With
    // no %INCLUDE% directory (unset, empty, only separators, or /X), stop the
    // clang MSVC driver from autodetecting a Visual Studio / Windows SDK
    // install: -nostdlibinc keeps clang's builtin headers and -I.
    std::optional<std::string> Inc = sys::Process::GetEnv("INCLUDE");
    SmallVector<StringRef, 8> IncDirs;
    if (Inc)
      StringRef(*Inc).split(IncDirs, ";", /*MaxSplit=*/-1, /*KeepEmpty=*/false);
    if (IncDirs.empty())
      Args.push_back("-nostdlibinc");
  }
  // openrt RC-PREPROCESS-TEXT: rc.exe searches the directory of the script
  // first, also for "#include <...>" (observed).
  bool Prepare = !Opts.Preprocessor && !Opts.IsWindres;
  std::string ScriptDir = std::string(sys::path::parent_path(Src));
  if (ScriptDir.empty())
    ScriptDir = ".";
  if (Prepare) {
    Args.push_back("-I");
    Args.push_back(ScriptDir);
  }
  llvm::append_range(Args, Opts.PreprocessArgs);
  // openrt RC-PREPROCESS-TEXT: clang reads a copy of the script prepared as
  // rc.exe's preprocessor reads it; "#include" with quotes still finds files
  // next to the script.
  std::string Prepared, SrcDir;
  if (Prepare) {
    if (auto Buf = MemoryBuffer::getFile(Src, /*IsText=*/false)) {
      SmallString<128> Abs(Src);
      sys::fs::make_absolute(Abs);
      SrcDir = std::string(sys::path::parent_path(Abs));
      Prepared = createTempFile(sys::path::stem(Src), "rc");
      TempPreparedFile.setFile(Prepared);
      std::error_code EC;
      raw_fd_ostream OS(Prepared, EC, sys::fs::OF_None);
      if (EC)
        fatalError("Unable to write '" + Prepared + "': " + EC.message());
      StringRef Text = (*Buf)->getBuffer();
      std::optional<std::string> Utf8 = utf16ToUtf8(Text);
      if (Utf8)
        Text = *Utf8;
      else // (The mark in front of 8-bit text, which rc.exe takes.)
        Text.consume_front(StringRef("\xff\xfe", 2));
      OS << prepareSource(Src, Text, Utf8 ? int(CpUtf8) : Opts.Params.CodePage,
                          !Utf8);
      Args.push_back("-iquote");
      Args.push_back(SrcDir);
    }
  }
  Args.push_back(Prepared.empty() ? Src : StringRef(Prepared));
  Args.push_back("-o");
  Args.push_back(Dst);
  if (Opts.PrintCmdAndExit || Opts.BeVerbose) {
    for (const auto &A : Args) {
      outs() << " ";
      sys::printArg(outs(), A, Opts.PrintCmdAndExit);
    }
    outs() << "\n";
    if (Opts.PrintCmdAndExit) {
      OutputOnError.releaseFile();
      exit(0);
    }
  }
  // The llvm Support classes don't handle reading from stdout of a child
  // process; otherwise we could avoid using a temp file.
  std::string ErrMsg;
  std::optional<StringRef> Redirects[3];
  std::string ErrFile;
  if (!Prepared.empty()) {
    ErrFile = createTempFile("preproc", "txt");
    TempPreprocMessages.setFile(ErrFile);
    Redirects[2] = ErrFile;
  }
  int Res = sys::ExecuteAndWait(
      Args[0], Args, /*Env=*/std::nullopt,
      ErrFile.empty() ? ArrayRef<std::optional<StringRef>>()
                      : ArrayRef<std::optional<StringRef>>(Redirects),
      /*SecondsToWait=*/0, /*MemoryLimit=*/0, &ErrMsg);
  if (!ErrFile.empty())
    if (auto Messages = MemoryBuffer::getFile(ErrFile, /*IsText=*/true))
      printPreprocessorMessages((*Messages)->getBuffer());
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
    // The windres mode keeps 0 (only ASCII).
    if (Opts.Params.CodePage != CpAcp)
      checkCodePageOption(Opts.Params.CodePage, /*RcMessages=*/false);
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

RcOptions parseRcOptions(ArrayRef<const char *> ArgsArr,
                         ArrayRef<const char *> InputArgsArray) {
  RcOptTable T;
  RcOptions Opts;
  unsigned MAI, MAC;
  opt::InputArgList InputArgs = T.ParseArgs(ArgsArr, MAI, MAC);

  // The tool prints nothing when invoked with no command-line arguments.
  if (InputArgs.hasArg(OPT_help)) {
    T.printHelp(outs(), "llvm-rc [options] file...", "LLVM Resource Converter",
                false);
    exit(0);
  }

  std::vector<std::string> InArgsInfo = InputArgs.getAllArgValues(OPT_INPUT);
  llvm::append_range(InArgsInfo, InputArgsArray);
  if (InArgsInfo.size() != 1)
    rcFatal(1107, "invalid usage; use RC /? for Help");

  Opts.PrintCmdAndExit = InputArgs.hasArg(OPT__HASH_HASH_HASH);
  Opts.Triple = getClangClTriple();
  for (const auto *Arg :
       InputArgs.filtered(OPT_includepath, OPT_define, OPT_undef)) {
    switch (Arg->getOption().getID()) {
    case OPT_includepath:
      Opts.PreprocessArgs.push_back("-I");
      break;
    case OPT_define:
      Opts.PreprocessArgs.push_back("-D");
      break;
    case OPT_undef:
      Opts.PreprocessArgs.push_back("-U");
      break;
    }
    Opts.PreprocessArgs.push_back(Arg->getValue());
  }

  Opts.InputFile = InArgsInfo[0];
  Opts.BeVerbose = InputArgs.hasArg(OPT_verbose);
  Opts.Preprocess = !InputArgs.hasArg(OPT_no_preprocess);
  Opts.Params.Include = InputArgs.getAllArgValues(OPT_includepath);
  Opts.Params.NoInclude = InputArgs.hasArg(OPT_noinclude);
  if (Opts.Params.NoInclude) {
    // Clear the INLCUDE variable for the external preprocessor
#ifdef _WIN32
    ::_putenv("INCLUDE=");
#else
    ::unsetenv("INCLUDE");
#endif
  }
  // openrt RC-DEFAULT-CODEPAGE: rc.exe reads a script without /c in the ANSI
  // code page (observed, SDK 10.0.26100 rc.exe on a 1252 host: the UTF-8
  // bytes C2 A9 of "(c)" become U+00C2 U+00A9, no error); llvm-rc refused any
  // non-ASCII byte without /C. The default is 1252, as in the windres mode,
  // fixed so that a build does not depend on the host locale.
  Opts.Params.CodePage = CpWin1252;
  if (InputArgs.hasArg(OPT_codepage)) {
    if (InputArgs.getLastArgValue(OPT_codepage)
            .getAsInteger(10, Opts.Params.CodePage))
      rcFatal(1205, "invalid code page");
    checkCodePageOption(Opts.Params.CodePage, /*RcMessages=*/true);
  }
  Opts.IsDryRun = InputArgs.hasArg(OPT_dry_run);
  auto OutArgsInfo = InputArgs.getAllArgValues(OPT_fileout);
  if (OutArgsInfo.empty()) {
    SmallString<128> OutputFile(Opts.InputFile);
    llvm::sys::fs::make_absolute(OutputFile);
    llvm::sys::path::replace_extension(OutputFile, "res");
    OutArgsInfo.push_back(std::string(OutputFile));
  }
  if (!Opts.IsDryRun) {
    if (OutArgsInfo.size() != 1)
      fatalError(
          "No more than one output file should be provided (using /FO flag).");
    Opts.OutputFile = OutArgsInfo[0];
  }
  Opts.AppendNull = InputArgs.hasArg(OPT_add_null);
  if (InputArgs.hasArg(OPT_lang_id)) {
    StringRef Val = InputArgs.getLastArgValue(OPT_lang_id);
    Val.consume_front_insensitive("0x");
    if (Val.getAsInteger(16, Opts.LangId))
      rcFatal(1203, "invalid language ID or language name specified.");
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

void doRc(std::string Src, std::string Dest, RcOptions &Opts,
          const char *Argv0) {
  if (!Opts.IsDryRun)
    OutputOnError.setFile(Dest);
  // openrt RC-MESSAGES: rc mode reports as rc.exe does.
  bool RcMessages = !Opts.IsWindres;
  if (RcMessages && !sys::fs::exists(Src))
    rcFatal(1110, "could not open " + Src);
  std::optional<std::string> Utf8Script;
  if (RcMessages)
    if (auto Script = MemoryBuffer::getFile(Src, /*IsText=*/false))
      Utf8Script = utf16ToUtf8((*Script)->getBuffer());
  Opts.Params.Utf16Source = Utf8Script.has_value();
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
  if (!Opts.Preprocess && Utf8Script) {
    llvm::erase(*Utf8Script, '\r');
    Contents = *Utf8Script;
  }

  std::vector<std::pair<size_t, int>> PragmaCodePages;
  std::vector<SourceLine> Lines;
  std::vector<CodePageError> PragmaErrors;
  std::string FilteredContents =
      filterCppOutput(Contents, &PragmaCodePages, &Lines, Src,
                      RcMessages ? &PragmaErrors : nullptr);
  // openrt RC-MESSAGES: rc.exe gives the line before the pragma's (none for
  // the first line).
  // The directory of the script is passed to clang as an absolute path;
  // messages have it as it was given.
  SmallString<128> SrcDir(Src);
  sys::fs::make_absolute(SrcDir);
  sys::path::remove_filename(SrcDir);
  auto GivenName = [&](std::string &File) {
    StringRef Rest = File;
    if (File != Src && Rest.consume_front(SrcDir) && !Rest.empty() &&
        sys::path::is_separator(Rest[0])) {
      SmallString<128> Name(sys::path::parent_path(Src));
      sys::path::append(Name, Rest.drop_front());
      File = std::string(Name);
    }
  };
  for (SourceLine &L : Lines)
    GivenName(L.File);
  for (const CodePageError &E : PragmaErrors) {
    if (E.Line > 1)
      outs() << E.File << "(" << E.Line - 1 << ") : ";
    outs() << (E.Fatal ? "fatal " : "") << "error RC" << E.Code << ": "
           << E.Text << "\n";
    if (E.Fatal)
      exit(1);
  }
  if (!PragmaErrors.empty()) {
    outs() << "fatal error RC1116: RC terminating after preprocessor errors\n";
    exit(int(std::min<size_t>(PragmaErrors.size() + 1, 255)));
  }

  WriterParams &Params = Opts.Params;
  // openrt RC-PRAGMA-CODEPAGE: the text after "#pragma code_page(N)" is read
  // in code page N, as rc.exe does (Visual Studio writes code_page(1251),
  // (932), ... in every language block).
  Params.RcMode = RcMessages;
  Params.ScriptBegin = FilteredContents.data();
  Params.LineBreakMarkers = Opts.Preprocess && !Opts.Preprocessor && RcMessages;
  Params.ScriptEnd = FilteredContents.data() + FilteredContents.size();
  for (const auto &[Offset, CP] : PragmaCodePages)
    Params.CodePageChanges.emplace_back(FilteredContents.data() + Offset, CP);
  // openrt RC-STRING-CHARS: the first pragma before any statement (see
  // WriterParams::FirstPragmaKeepsNarrow).
  if (!PragmaCodePages.empty() &&
      StringRef(FilteredContents).take_front(PragmaCodePages[0].first).trim()
          .empty())
    Params.FirstPragmaKeepsNarrow = true;

  // openrt RC-STRING-CHARS: lead bytes in strings by the code page in effect.
  auto CodePageAt = [&](size_t Offset) {
    return Params.codePageAt(StringRef(FilteredContents).substr(Offset, 1));
  };
  std::vector<RCToken> Tokens;
  if (!RcMessages || Opts.BeVerbose) {
    auto TokensOrErr = tokenizeRC(FilteredContents, Opts.IsWindres, CodePageAt);
    // The rc mode reads tokens as it parses (RcExeParser).
    if (TokensOrErr)
      Tokens = std::move(*TokensOrErr);
    else if (RcMessages)
      consumeError(TokensOrErr.takeError());
    else
      ExitOnErr(TokensOrErr.takeError());
  }

  if (Opts.BeVerbose) {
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

  SmallString<128> InputFile(Src);
  llvm::sys::fs::make_absolute(InputFile);
  Params.InputFilePath = InputFile;


  std::unique_ptr<ResourceFileWriter> Visitor;

  if (!Opts.IsDryRun) {
    std::error_code EC;
    auto FOut = std::make_unique<raw_fd_ostream>(
        Dest, EC, sys::fs::FA_Read | sys::fs::FA_Write);
    if (EC)
      fatalError("Error opening output file '" + Dest + "': " + EC.message());
    Visitor = std::make_unique<ResourceFileWriter>(Params, std::move(FOut));
    Visitor->AppendNull = Opts.AppendNull;

    ExitOnErr(NullResource().visit(Visitor.get()));

    unsigned PrimaryLangId = Opts.LangId & 0x3ff;
    unsigned SubLangId = Opts.LangId >> 10;
    ExitOnErr(LanguageResource(PrimaryLangId, SubLangId).visit(Visitor.get()));
  }

  if (RcMessages) {
    rc::RcDiagnostics Diag(FilteredContents, Lines, Src,
                           Params.LineBreakMarkers);
    // openrt RC-MESSAGES: the errors of rc.exe's parser and, in the same
    // order, of writing the statements.
    auto Decode = [&](StringRef Str) {
      if (Visitor)
        return Visitor->decodeString(Str);
      Str = Str.drop_front(Str.find('"') + 1).drop_back(1);
      return std::vector<UTF16>(Str.bytes_begin(), Str.bytes_end());
    };
    rc::RcExeParser Parser(FilteredContents, CodePageAt, Decode, Diag,
                           Opts.LangId);
    const char *Where = nullptr;
    while (auto Resource = Parser.next(Where)) {
      if (Opts.BeVerbose)
        Resource->log(outs());
      if (Opts.IsDryRun)
        continue;
      handleAllErrors(
          Resource->visit(Visitor.get()),
          [&](const rc::RcMessageError &E) {
            Diag.error(Where, E.Code, E.Text);
          },
          [&](const ErrorInfoBase &E) { Diag.error(Where, 0, E.message()); });
    }
    if (Diag.errors())
      Diag.exitWithErrors();
  } else {
    rc::RCParser Parser{std::move(Tokens)};
    while (!Parser.isEof()) {
      auto Resource = ExitOnErr(Parser.parseSingleResource());
      if (Opts.BeVerbose)
        Resource->log(outs());
      if (!Opts.IsDryRun)
        ExitOnErr(Resource->visit(Visitor.get()));
    }
  }

  // STRINGTABLE resources come at the very end.
  if (!Opts.IsDryRun)
    ExitOnErr(Visitor->dumpAllStringTables());
  // The output is complete; it is kept.
  Visitor.reset();
  OutputOnError.releaseFile();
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
    doRc(Opts.InputFile, ResFile, Opts, Argv[0]);
  } else {
    ResFile = Opts.InputFile;
  }
  if (Opts.OutputFormat == Coff) {
    doCvtres(ResFile, Opts.OutputFile, Opts.Triple);
  }

  return 0;
}
