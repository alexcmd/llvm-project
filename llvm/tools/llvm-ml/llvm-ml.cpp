//===-- llvm-ml.cpp - masm-compatible assembler -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A simple driver around MasmParser; based on llvm-mc.
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/StringSwitch.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Support/VCSRevision.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCInstPrinter.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCTargetOptionsCommandFlags.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/Compression.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/FormattedStream.h"
#include "llvm/Support/LLVMDriver.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/WithColor.h"
#include "llvm/TargetParser/Host.h"
#include <ctime>
#include <optional>

using namespace llvm;
using namespace llvm::opt;

namespace {

enum ID {
  OPT_INVALID = 0, // This is not an option ID.
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};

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

class MLOptTable : public opt::GenericOptTable {
public:
  MLOptTable()
      : opt::GenericOptTable(OptionStrTable, OptionPrefixesTable, InfoTable,
                             /*IgnoreCase=*/false) {}
};
} // namespace

static Triple GetTriple(StringRef ProgName, opt::InputArgList &Args) {
  // Figure out the target triple.
  StringRef DefaultBitness = "32";
  SmallString<255> Program = ProgName;
  sys::path::replace_extension(Program, "");
  if (Program.ends_with("ml64"))
    DefaultBitness = "64";

  StringRef TripleName =
      StringSwitch<StringRef>(Args.getLastArgValue(OPT_bitness, DefaultBitness))
          .Case("32", "i386-pc-windows")
          .Case("64", "x86_64-pc-windows")
          .Default("");
  return Triple(Triple::normalize(TripleName));
}

static std::unique_ptr<ToolOutputFile> GetOutputStream(StringRef Path) {
  std::error_code EC;
  auto Out = std::make_unique<ToolOutputFile>(Path, EC, sys::fs::OF_None);
  if (EC) {
    WithColor::error() << EC.message() << '\n';
    return nullptr;
  }

  return Out;
}

static int AsLexInput(SourceMgr &SrcMgr, MCAsmInfo &MAI, raw_ostream &OS) {
  AsmLexer Lexer(MAI);
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(SrcMgr.getMainFileID())->getBuffer());
  Lexer.setLexMasmIntegers(true);
  Lexer.useMasmDefaultRadix(true);
  Lexer.setLexMasmHexFloats(true);
  Lexer.setLexMasmStrings(true);

  bool Error = false;
  while (Lexer.Lex().isNot(AsmToken::Eof)) {
    Lexer.getTok().dump(OS);
    OS << "\n";
    if (Lexer.getTok().getKind() == AsmToken::Error)
      Error = true;
  }

  return Error;
}

namespace {
/// A MASM parser and its settings from the command line.
struct MasmAssembler {
  std::unique_ptr<MCAsmParser> Parser;
  std::unique_ptr<MCTargetAsmParser> TAP;

  /// \returns true after an error.
  bool init(StringRef ProgName, const Target &TheTarget, SourceMgr &SrcMgr,
            MCContext &Ctx, MCStreamer &Str, const MCAsmInfo &MAI,
            const MCSubtargetInfo &STI, const MCInstrInfo &MCII,
            const struct tm &TM, const opt::ArgList &InputArgs) {
    Parser.reset(createMCMasmParser(SrcMgr, Ctx, Str, MAI, TM, 0));
    TAP.reset(TheTarget.createMCAsmParser(STI, *Parser, MCII));
    if (!TAP) {
      WithColor::error(errs(), ProgName)
          << "this target does not support assembly parsing.\n";
      return true;
    }

    Parser->setShowParsedOperands(InputArgs.hasArg(OPT_show_inst_operands));
    Parser->setTargetParser(*TAP);
    Parser->getLexer().setLexMasmIntegers(true);
    Parser->getLexer().useMasmDefaultRadix(true);
    Parser->getLexer().setLexMasmHexFloats(true);
    Parser->getLexer().setLexMasmStrings(true);

    for (StringRef Define : InputArgs.getAllArgValues(OPT_define)) {
      const auto NameValue = Define.split('=');
      StringRef Name = NameValue.first, Value = NameValue.second;
      if (Parser->defineMacro(Name, Value)) {
        WithColor::error(errs(), ProgName)
            << "can't define macro '" << Name << "' = '" << Value << "'\n";
        return true;
      }
    }
    return false;
  }
};

/// MASM reads a source twice; here the first time, without output and
/// messages. What refers to a later definition uses the result.
struct MasmFirstPass {
  SmallVector<char, 0> Object;
  raw_svector_ostream OS{Object};
  SourceMgr SrcMgr;
  MCContext Ctx;
  std::unique_ptr<MCObjectFileInfo> MOFI;
  std::unique_ptr<MCStreamer> Str;
  MasmAssembler Assembler;

  MasmFirstPass(const Target &TheTarget, const MCContext &MainCtx,
                const SourceMgr &Main, const MCSubtargetInfo &STI,
                const MCInstrInfo &MCII)
      : Ctx(MainCtx.getTargetTriple(), MainCtx.getAsmInfo(),
            *MainCtx.getRegisterInfo(), STI, &SrcMgr) {
    auto Ignore = [](const SMDiagnostic &, void *) {};
    SrcMgr.setDiagHandler(Ignore);
    SrcMgr.setIncludeDirs(Main.getIncludeDirs().vec());
    SrcMgr.setVirtualFileSystem(vfs::getRealFileSystem());
    const MemoryBuffer &Source = *Main.getMemoryBuffer(Main.getMainFileID());
    SrcMgr.AddNewSourceBuffer(
        MemoryBuffer::getMemBuffer(Source.getMemBufferRef()), SMLoc());
    MOFI.reset(TheTarget.createMCObjectFileInfo(Ctx, /*PIC=*/false,
                                                /*LargeCodeModel=*/true));
    Ctx.setObjectFileInfo(MOFI.get());
    Ctx.setDiagnosticHandler([](const SMDiagnostic &, bool, const SourceMgr &,
                                std::vector<const MDNode *> &) {});
    // An object streamer: label differences are known.
    auto *CE = TheTarget.createMCCodeEmitter(MCII, Ctx);
    auto *MAB = TheTarget.createMCAsmBackend(STI, *MainCtx.getRegisterInfo(),
                                             Ctx.getTargetOptions());
    Str.reset(TheTarget.createMCObjectStreamer(
        Ctx.getTargetTriple(), Ctx, std::unique_ptr<MCAsmBackend>(MAB),
        MAB->createObjectWriter(OS), std::unique_ptr<MCCodeEmitter>(CE), STI));
  }
};
} // end anonymous namespace

static int AssembleInput(StringRef ProgName, const Target *TheTarget,
                         SourceMgr &SrcMgr, MCContext &Ctx, MCStreamer &Str,
                         MCAsmInfo &MAI, MCSubtargetInfo &STI,
                         MCInstrInfo &MCII, MCTargetOptions &MCOptions,
                         const opt::ArgList &InputArgs,
                         const MasmDebugInfoOptions *DebugInfo) {
  struct tm TM;
  time_t Timestamp;
  if (InputArgs.hasArg(OPT_timestamp)) {
    StringRef TimestampStr = InputArgs.getLastArgValue(OPT_timestamp);
    int64_t IntTimestamp;
    if (TimestampStr.getAsInteger(10, IntTimestamp)) {
      WithColor::error(errs(), ProgName)
          << "invalid timestamp '" << TimestampStr
          << "'; must be expressed in seconds since the UNIX epoch.\n";
      return 1;
    }
    Timestamp = IntTimestamp;
  } else {
    Timestamp = time(nullptr);
  }
  if (InputArgs.hasArg(OPT_utc)) {
    // Not thread-safe.
    TM = *gmtime(&Timestamp);
  } else {
    // Not thread-safe.
    TM = *localtime(&Timestamp);
  }

  MasmFirstPass First(*TheTarget, Ctx, SrcMgr, STI, MCII);
  MasmAssembler Assembler;
  if (First.Assembler.init(ProgName, *TheTarget, First.SrcMgr, First.Ctx,
                           *First.Str, MAI, STI, MCII, TM, InputArgs) ||
      Assembler.init(ProgName, *TheTarget, SrcMgr, Ctx, Str, MAI, STI, MCII, TM,
                     InputArgs))
    return 1;

  First.Assembler.Parser->startMasmFirstPass();
  First.Assembler.Parser->Run(/*NoInitialTextSection=*/true,
                              /*NoFinalize=*/true);

  MCAsmParser *Parser = Assembler.Parser.get();
  Parser->setMasmFirstPass(*First.Assembler.Parser);
  if (DebugInfo)
    Parser->enableMasmDebugInfo(*DebugInfo);

  int Res = Parser->Run(/*NoInitialTextSection=*/true);

  return Res;
}

int llvm_ml_main(int Argc, char **Argv, const llvm::ToolContext &) {
  StringRef ProgName = sys::path::filename(Argv[0]);

  // Initialize targets and assembly printers/parsers.
  llvm::InitializeAllTargetInfos();
  llvm::InitializeAllTargetMCs();
  llvm::InitializeAllAsmParsers();
  llvm::InitializeAllDisassemblers();

  MLOptTable T;
  unsigned MissingArgIndex, MissingArgCount;
  ArrayRef<const char *> ArgsArr = ArrayRef(Argv + 1, Argc - 1);
  opt::InputArgList InputArgs =
      T.ParseArgs(ArgsArr, MissingArgIndex, MissingArgCount);

  // ML-UNKNOWN-OPTION: ML64.EXE warns about an option it does not know
  // (A4018, on stdout) and goes on; under /WX the warning fails the run; /W0
  // and /w silence it, also under /WX. A run left without a source file ends
  // with A1017.
  bool NoWarnings = false;
  if (const opt::Arg *A =
          InputArgs.getLastArg(OPT_warning_level, OPT_no_warnings))
    NoWarnings = A->getOption().matches(OPT_no_warnings) ||
                 StringRef(A->getValue()) == "0";
  bool SawUnknownOption = false, WarnedUnknownOption = false;
  auto WarnUnknownOption = [&](StringRef Spelling) {
    SawUnknownOption = true;
    if (NoWarnings)
      return;
    outs() << "MASM : warning A4018:invalid command-line option : " << Spelling
           << '\n';
    WarnedUnknownOption = true;
  };
  for (auto *Arg : InputArgs.filtered(OPT_error_report)) {
    StringRef V = Arg->getValue();
    if (V != "prompt" && V != "queue" && V != "send" && V != "none")
      WarnUnknownOption(Arg->getAsString(InputArgs));
  }
  MasmDebugInfoOptions DebugInfo;
  for (auto *Arg : InputArgs.filtered(OPT_file_hash)) {
    StringRef V = Arg->getValue();
    if (V == "MD5")
      DebugInfo.Checksum = MasmDebugInfoOptions::MD5;
    else if (V == "SHA_256")
      DebugInfo.Checksum = MasmDebugInfoOptions::SHA256;
    else if (V == "SHA384")
      DebugInfo.Checksum = MasmDebugInfoOptions::SHA384;
    else if (V == "SHA512")
      DebugInfo.Checksum = MasmDebugInfoOptions::SHA512;
    else
      WarnUnknownOption(Arg->getAsString(InputArgs));
  }
  for (auto *Arg : InputArgs.filtered(OPT_UNKNOWN))
    WarnUnknownOption(Arg->getAsString(InputArgs));

  // ML-ASSEMBLING: ML64.EXE prints this line on stdout for each source, also
  // with /nologo and for a file that it then cannot open; not with /quiet. Not
  // here for output that is no object (-filetype=s, -as-lex) or is written to
  // stdout.
  auto PrintAssembling = [&](StringRef Name) {
    if (InputArgs.hasArg(OPT_quiet, OPT_as_lex) ||
        InputArgs.getLastArgValue(OPT_filetype, "obj") != "obj" ||
        InputArgs.getLastArgValue(OPT_output_file) == "-")
      return;
    outs() << " Assembling: " << Name << '\n';
    outs().flush();
  };

  std::string InputFilename;
  for (auto *Arg : InputArgs.filtered(OPT_INPUT)) {
    std::string ArgString = Arg->getAsString(InputArgs);
    bool IsFile = false;
    std::error_code IsFileEC =
        llvm::sys::fs::is_regular_file(ArgString, IsFile);
    // A '/name' that is not a file is an option ML64.EXE does not know.
    // (ML64.EXE reads every '/name' as an option; an existing file is kept as
    // input here so that absolute paths work on hosts where they start with
    // '/'.)
    if (!IsFile && ArgString.size() > 1 && ArgString[0] == '/') {
      WarnUnknownOption(ArgString);
      continue;
    }
    if (ArgString == "-" || IsFile) {
      if (!InputFilename.empty()) {
        WithColor::warning()
            << "does not support multiple assembly files in one command; "
            << "ignoring '" << InputFilename << "'\n";
      }
      InputFilename = ArgString;
    } else {
      PrintAssembling(ArgString);
      std::string Diag;
      raw_string_ostream OS(Diag);
      OS << ArgString << ": " << IsFileEC.message();

      std::string Nearest;
      if (T.findNearest(ArgString, Nearest) < 2)
        OS << ", did you mean '" << Nearest << "'?";

      WithColor::error(errs(), ProgName) << OS.str() << '\n';
      exit(1);
    }
  }
  for (auto *Arg : InputArgs.filtered(OPT_assembly_file)) {
    if (!InputFilename.empty()) {
      WithColor::warning(errs(), ProgName)
          << "does not support multiple assembly files in one command; "
          << "ignoring '" << InputFilename << "'\n";
    }
    InputFilename = Arg->getValue();
  }

  if (WarnedUnknownOption && InputArgs.hasArg(OPT_fatal_warnings))
    return 1;

  for (auto *Arg : InputArgs.filtered(OPT_unsupported_Group)) {
    WithColor::warning(errs(), ProgName)
        << "ignoring unsupported '" << Arg->getOption().getName()
        << "' option\n";
  }

  if (InputArgs.hasArg(OPT_debug)) {
    DebugFlag = true;
  }
  for (auto *Arg : InputArgs.filtered(OPT_debug_only)) {
    setCurrentDebugTypes(Arg->getValues().data(), Arg->getNumValues());
  }

  if (InputArgs.hasArg(OPT_version)) {
    // Same identity string as clang/lld: openrt marker + fork commit.
    outs() << ProgName << " version " LLVM_VERSION_STRING " (" LLVM_REPOSITORY
           << " " << LLVM_REVISION << ")\n";
    return 0;
  }
  if (InputArgs.hasArg(OPT_help)) {
    std::string Usage = llvm::formatv("{0} [ /options ] file", ProgName).str();
    T.printHelp(outs(), Usage.c_str(), "LLVM MASM Assembler",
                /*ShowHidden=*/false);
    return 0;
  } else if (InputFilename.empty() && SawUnknownOption) {
    outs() << "MASM : fatal error A1017:missing source filename\n";
    return 1;
  } else if (InputFilename.empty()) {
    outs() << "USAGE: " << ProgName << " [ /options ] file\n"
           << "Run \"" << ProgName << " /?\" or \"" << ProgName
           << " /help\" for more info.\n";
    return 0;
  }

  MCTargetOptions MCOptions;
  MCOptions.AssemblyLanguage = "masm";
  MCOptions.MCFatalWarnings = InputArgs.hasArg(OPT_fatal_warnings);
  // ML.EXE: /W0 and /w disable warnings (also under /WX); /W1-/W3 are the
  // default behavior; any other level is ignored with a warning.
  if (const Arg *A =
          InputArgs.getLastArg(OPT_warning_level, OPT_no_warnings)) {
    StringRef Level =
        A->getOption().matches(OPT_no_warnings) ? "0" : A->getValue();
    if (Level == "0")
      MCOptions.MCNoWarn = true;
    else if (Level != "1" && Level != "2" && Level != "3")
      WithColor::warning(errs(), ProgName)
          << "invalid command-line option value, default is used: '"
          << A->getAsString(InputArgs) << "'\n";
  }
  MCOptions.MCSaveTempLabels = InputArgs.hasArg(OPT_save_temp_labels);
  MCOptions.ShowMCInst = InputArgs.hasArg(OPT_show_inst);
  MCOptions.X86MasmBugCompat = InputArgs.hasArg(OPT_ml64_bugcompat);
  MCOptions.X86MasmEncoding =
      InputArgs.hasArg(OPT_ml64_encoding) || MCOptions.X86MasmBugCompat;
  MCOptions.X86MasmFunctionSections =
      InputArgs.hasFlag(OPT_function_sections, OPT_no_function_sections, false);
  MCOptions.AsmVerbose = true;

  Triple TheTriple = GetTriple(ProgName, InputArgs);
  std::string Error;
  const Target *TheTarget = TargetRegistry::lookupTarget("", TheTriple, Error);
  if (!TheTarget) {
    WithColor::error(errs(), ProgName) << Error;
    return 1;
  }
  bool SafeSEH = InputArgs.hasArg(OPT_safeseh);
  if (SafeSEH && !(TheTriple.isArch32Bit() && TheTriple.isX86())) {
    // (ML64.EXE takes /safeseh and says nothing.)
    if (!TheTriple.isX86())
      WithColor::warning()
          << "/safeseh applies only to 32-bit X86 platforms; ignoring.\n";
    SafeSEH = false;
  }
  MCOptions.X86MasmSafeSEH = SafeSEH;
  MCOptions.MasmObject = true;

  bool UnwindV3 = InputArgs.hasArg(OPT_unwindv3);
  if (UnwindV3 && !TheTriple.isArch64Bit()) {
    WithColor::warning()
        << "/unwindv3 applies only to 64-bit X86 platforms; ignoring\n";
    UnwindV3 = false;
  }

  PrintAssembling(InputFilename);
  ErrorOr<std::unique_ptr<MemoryBuffer>> BufferPtr =
      MemoryBuffer::getFileOrSTDIN(InputFilename);
  if (std::error_code EC = BufferPtr.getError()) {
    WithColor::error(errs(), ProgName)
        << InputFilename << ": " << EC.message() << '\n';
    return 1;
  }

  SourceMgr SrcMgr;

  // Tell SrcMgr about this buffer, which is what the parser will pick up.
  SrcMgr.AddNewSourceBuffer(std::move(*BufferPtr), SMLoc());

  // Record the location of the include directories so that the lexer can find
  // included files later.
  std::vector<std::string> IncludeDirs =
      InputArgs.getAllArgValues(OPT_include_path);
  if (!InputArgs.hasArg(OPT_ignore_include_envvar)) {
    if (std::optional<std::string> IncludeEnvVar =
            llvm::sys::Process::GetEnv("INCLUDE")) {
      SmallVector<StringRef, 8> Dirs;
      StringRef(*IncludeEnvVar)
          .split(Dirs, ";", /*MaxSplit=*/-1, /*KeepEmpty=*/false);
      IncludeDirs.reserve(IncludeDirs.size() + Dirs.size());
      for (StringRef Dir : Dirs)
        IncludeDirs.push_back(Dir.str());
    }
  }
  SrcMgr.setIncludeDirs(IncludeDirs);
  SrcMgr.setVirtualFileSystem(vfs::getRealFileSystem());

  std::unique_ptr<MCRegisterInfo> MRI(TheTarget->createMCRegInfo(TheTriple));
  assert(MRI && "Unable to create target register info!");

  std::unique_ptr<MCAsmInfo> MAI(
      TheTarget->createMCAsmInfo(*MRI, TheTriple, MCOptions));
  assert(MAI && "Unable to create target asm info!");

  MAI->setPreserveAsmComments(InputArgs.hasArg(OPT_preserve_comments));

  std::unique_ptr<MCSubtargetInfo> STI(
      TheTarget->createMCSubtargetInfo(TheTriple, /*CPU=*/"", /*Features=*/""));
  if (!STI) {
    WithColor::error(errs(), ProgName) << "unable to create subtarget info\n";
    exit(1);
  }

  // FIXME: This is not pretty. MCContext has a ptr to MCObjectFileInfo and
  // MCObjectFileInfo needs a MCContext reference in order to initialize itself.
  MCContext Ctx(TheTriple, *MAI, *MRI, *STI, &SrcMgr);
  // ML.EXE's numbers and texts, also for what is found when writing.
  Ctx.setDiagnosticHandler([Is64Bit = TheTriple.isArch64Bit()](
                               const SMDiagnostic &Diag, bool,
                               const SourceMgr &, std::vector<const MDNode *> &) {
    if (Diag.getKind() != SourceMgr::DK_Error || !Diag.getSourceMgr()) {
      Diag.print(nullptr, errs());
      return;
    }
    SMDiagnostic Translated(
        *Diag.getSourceMgr(), Diag.getLoc(), Diag.getFilename(),
        Diag.getLineNo(), Diag.getColumnNo(), Diag.getKind(),
        getMasmErrorMessage(Diag, Is64Bit), Diag.getLineContents(),
        Diag.getRanges());
    Translated.print(nullptr, errs());
  });
  std::unique_ptr<MCObjectFileInfo> MOFI(TheTarget->createMCObjectFileInfo(
      Ctx, /*PIC=*/false, /*LargeCodeModel=*/true));
  Ctx.setObjectFileInfo(MOFI.get());

  // ML-PATHMAP: -fdebug-prefix-map=OLD=NEW and /pathmap:OLD=NEW.
  for (const opt::Arg *A : InputArgs.filtered(OPT_debug_prefix_map)) {
    StringRef Value = A->getValue();
    auto [From, To] = Value.split('=');
    if (From.empty() || !Value.contains('=')) {
      WithColor::error(errs(), ProgName)
          << "invalid argument '" << Value
          << "' to -fdebug-prefix-map; expected <old>=<new>\n";
      return 1;
    }
    Ctx.addDebugPrefixMapEntry(From.str(), To.str());
  }
  auto RemapPath = [&Ctx](StringRef Path) {
    SmallString<256> Mapped(Path);
    Ctx.remapDebugPath(Mapped);
    return std::string(Mapped);
  };

  // Set compilation information.
  SmallString<128> CWD;
  if (!sys::fs::current_path(CWD))
    Ctx.setCompilationDir(CWD);
  Ctx.setMainFileName(InputFilename);

  StringRef FileType = InputArgs.getLastArgValue(OPT_filetype, "obj");
  SmallString<255> DefaultOutputFilename;
  if (InputArgs.hasArg(OPT_as_lex)) {
    DefaultOutputFilename = "-";
  } else {
    DefaultOutputFilename = InputFilename;
    sys::path::replace_extension(DefaultOutputFilename, FileType);
  }
  const StringRef OutputFilename =
      InputArgs.getLastArgValue(OPT_output_file, DefaultOutputFilename);
  std::unique_ptr<ToolOutputFile> Out = GetOutputStream(OutputFilename);
  if (!Out)
    return 1;

  std::unique_ptr<buffer_ostream> BOS;
  raw_pwrite_stream *OS = &Out->os();
  std::unique_ptr<MCStreamer> Str;

  std::unique_ptr<MCInstrInfo> MCII(TheTarget->createMCInstrInfo());
  assert(MCII && "Unable to create instruction info!");

  if (FileType == "s") {
    const bool OutputATTAsm = InputArgs.hasArg(OPT_output_att_asm);
    const unsigned OutputAsmVariant = OutputATTAsm ? 0U   // ATT dialect
                                                   : 1U;  // Intel dialect
    std::unique_ptr<MCInstPrinter> IP(TheTarget->createMCInstPrinter(
        TheTriple, OutputAsmVariant, *MAI, *MCII, *MRI));

    if (!IP) {
      WithColor::error()
          << "unable to create instruction printer for target triple '"
          << TheTriple.normalize() << "' with "
          << (OutputATTAsm ? "ATT" : "Intel") << " assembly variant.\n";
      return 1;
    }

    // Set the display preference for hex vs. decimal immediates.
    IP->setPrintImmHex(InputArgs.hasArg(OPT_print_imm_hex));

    // Set up the AsmStreamer.
    std::unique_ptr<MCCodeEmitter> CE;
    if (InputArgs.hasArg(OPT_show_encoding))
      CE.reset(TheTarget->createMCCodeEmitter(*MCII, Ctx));

    std::unique_ptr<MCAsmBackend> MAB(
        TheTarget->createMCAsmBackend(*STI, *MRI, MCOptions));
    auto FOut = std::make_unique<formatted_raw_ostream>(*OS);
    Str.reset(TheTarget->createAsmStreamer(Ctx, std::move(FOut), std::move(IP),
                                           std::move(CE), std::move(MAB)));

  } else if (FileType == "null") {
    Str.reset(TheTarget->createNullStreamer(Ctx));
  } else if (FileType == "obj") {
    if (!Out->os().supportsSeeking()) {
      BOS = std::make_unique<buffer_ostream>(Out->os());
      OS = BOS.get();
    }

    MCCodeEmitter *CE = TheTarget->createMCCodeEmitter(*MCII, Ctx);
    MCAsmBackend *MAB = TheTarget->createMCAsmBackend(*STI, *MRI, MCOptions);
    Str.reset(TheTarget->createMCObjectStreamer(
        TheTriple, Ctx, std::unique_ptr<MCAsmBackend>(MAB),
        MAB->createObjectWriter(*OS), std::unique_ptr<MCCodeEmitter>(CE),
        *STI));
  } else {
    llvm_unreachable("Invalid file type!");
  }

  if (TheTriple.isOSBinFormatCOFF()) {
    // Emit an absolute @feat.00 symbol. This is a features bitfield read by
    // link.exe.
    int64_t Feat00Flags = 0x2;
    if (SafeSEH) {
      // According to the PE-COFF spec, the LSB of this value marks the object
      // for "registered SEH".  This means that all SEH handler entry points
      // must be registered in .sxdata.  Use of any unregistered handlers will
      // cause the process to terminate immediately.
      Feat00Flags |= 0x1;
    }
    // /guard:ehcont (last /guard:ehcont[-] wins): 0x4000, as ML64.EXE sets it.
    bool EHCont = false;
    for (const opt::Arg *A : InputArgs.filtered(OPT_guard)) {
      StringRef V = A->getValue();
      if (V == "ehcont" || V == "ehcont-")
        EHCont = V == "ehcont";
      else if (V != "cf" && V != "cf-")
        WithColor::warning()
            << "invalid command-line option: /guard:" << V << "\n";
    }
    if (EHCont)
      Feat00Flags |= 0x4000;
    // ML64.EXE (/ml64-encoding): a static @feat.00 with 0x10 always set; ML.EXE
    // the same, and 0x1 with /safeseh.
    bool Ml64Feat = (MCOptions.X86MasmEncoding && TheTriple.isArch64Bit()) ||
                    TheTriple.isArch32Bit();
    if (Ml64Feat)
      Feat00Flags = (Feat00Flags & ~0x2) | 0x10;
    MCSymbol *Feat00Sym = Ctx.getOrCreateSymbol("@feat.00");
    Feat00Sym->setRedefinable(true);
    if (!Ml64Feat)
      Str->emitSymbolAttribute(Feat00Sym, MCSA_Global);
    Str->emitAssignment(Feat00Sym, MCConstantExpr::create(Feat00Flags, Ctx));
  }

  if (UnwindV3)
    Str->setDefaultWinCFIUnwindVersion(3);

  int Res = 1;
  if (InputArgs.hasArg(OPT_as_lex)) {
    // -as-lex; Lex only, and output a stream of tokens
    Res = AsLexInput(SrcMgr, *MAI, Out->os());
  } else {
    // The object file's path, for the debug information.
    SmallString<128> ObjectName;
    if (OutputFilename != "-") {
      ObjectName = OutputFilename;
      sys::fs::make_absolute(ObjectName);
      sys::path::remove_dots(ObjectName, /*remove_dot_dot=*/true);
      sys::path::native(ObjectName);
    }
    const std::string MappedObjectName = RemapPath(ObjectName);
    DebugInfo.ObjectName = MappedObjectName;
    DebugInfo.Producer = "LLVM MASM Assembler version " LLVM_VERSION_STRING;
    // /Zi includes what /Zd asks for, in either order.
    DebugInfo.Symbols = InputArgs.hasArg(OPT_codeview_info);
    DebugInfo.Lines =
        DebugInfo.Symbols || InputArgs.hasArg(OPT_line_number_info);
    std::string Executable, WorkingDir, SourceName;
    if (DebugInfo.Symbols) {
      Executable = RemapPath(sys::fs::getMainExecutable(
          Argv[0], reinterpret_cast<void *>(&llvm_ml_main)));
      WorkingDir = RemapPath(CWD);
      SourceName = RemapPath(InputFilename);
      DebugInfo.WorkingDir = WorkingDir;
      DebugInfo.Executable = Executable;
      DebugInfo.SourceName = SourceName;
    }
    // An object file names itself and the assembler also without /Zi and /Zd.
    const bool HasDebugInfo =
        TheTriple.isOSBinFormatCOFF() && (DebugInfo.Lines || FileType == "obj");
    Res = AssembleInput(ProgName, TheTarget, SrcMgr, Ctx, *Str, *MAI, *STI,
                        *MCII, MCOptions, InputArgs,
                        HasDebugInfo ? &DebugInfo : nullptr);
  }

  // Keep output if no errors.
  if (Res == 0)
    Out->keep();
  return Res;
}
