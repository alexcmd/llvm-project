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

#include "llvm/ADT/STLExtras.h"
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
#include "llvm/Support/Program.h"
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

int llvm_ml_main(int Argc, char **Argv, const llvm::ToolContext &);

static Triple GetTriple(StringRef ProgName, const opt::ArgList &Args) {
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

/// The value of the last /Zp: none if it is not one of those of ML64.EXE.
static std::optional<unsigned> getStructAlignment(const opt::ArgList &Args) {
  StringRef Value = Args.getLastArgValue(OPT_structure_packing);
  unsigned Alignment = 1;
  if (!Value.empty() && (Value.getAsInteger(10, Alignment) ||
                         !isPowerOf2_32(Alignment) || Alignment > 16))
    return std::nullopt;
  return Alignment;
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

    // The last of them wins, as the options of the source later do.
    if (const opt::Arg *A = InputArgs.getLastArg(OPT_preserve_identifier_case,
                                                 OPT_preserve_extern_case,
                                                 OPT_uppercase_identifiers)) {
      if (A->getOption().matches(OPT_preserve_identifier_case))
        Ctx.setMasmCaseMap(MCContext::MasmCaseMap::None);
      else if (A->getOption().matches(OPT_uppercase_identifiers) &&
               Ctx.getTargetTriple().isArch32Bit())
        Ctx.setMasmCaseMap(MCContext::MasmCaseMap::All);
    }
    Parser->setMasmStructAlignment(getStructAlignment(InputArgs).value_or(1));
    if (InputArgs.hasArg(OPT_output_preprocessed))
      Parser->setMasmPreprocessedOutput(&outs());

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
  outs().flush(); // The text of /EP.

  MCAsmParser *Parser = Assembler.Parser.get();
  Parser->setMasmFirstPass(*First.Assembler.Parser);
  if (DebugInfo)
    Parser->enableMasmDebugInfo(*DebugInfo);

  int Res = Parser->Run(/*NoInitialTextSection=*/true);

  return Res;
}

/// A message about the command line, as ML64.EXE writes it.
static void printMessage(const Twine &Text) {
  outs() << "MASM : " << Text << "\r\n";
  outs().flush();
}

static int assembleFile(StringRef ProgName, const char *Argv0,
                        const std::string &InputFilename,
                        const std::string &OutputFilename,
                        MasmDebugInfoOptions DebugInfo,
                        const opt::InputArgList &InputArgs) {
  // ML-ASSEMBLING: ML64.EXE prints this line for each source, also with /nologo
  // and /Zs and for a file that it cannot open; not with /quiet or /EP. Not
  // here for output that is no object or that goes to stdout.
  if (!InputArgs.hasArg(OPT_quiet, OPT_output_preprocessed, OPT_as_lex) &&
      InputArgs.getLastArgValue(OPT_filetype, "obj") == "obj" &&
      OutputFilename != "-") {
    outs() << " Assembling: " << InputFilename << "\r\n";
    outs().flush();
  }

  MCTargetOptions MCOptions;
  MCOptions.AssemblyLanguage = "masm";
  MCOptions.MCFatalWarnings = InputArgs.hasArg(OPT_fatal_warnings);
  // ML.EXE: /W0 and /w disable warnings (also under /WX); /W1-/W3 are the
  // default behavior.
  if (const Arg *A =
          InputArgs.getLastArg(OPT_warning_level, OPT_no_warnings)) {
    StringRef Level =
        A->getOption().matches(OPT_no_warnings) ? "0" : A->getValue();
    if (Level == "0")
      MCOptions.MCNoWarn = true;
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

  ErrorOr<std::unique_ptr<MemoryBuffer>> BufferPtr =
      MemoryBuffer::getFileOrSTDIN(InputFilename);
  if (!BufferPtr) {
    printMessage("fatal error A1000:cannot open file : " + InputFilename);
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
  // /EP and /Zs assemble as well, for the messages; the object goes nowhere.
  const bool HasOutput =
      !InputArgs.hasArg(OPT_output_preprocessed, OPT_parse_only) ||
      InputArgs.hasArg(OPT_as_lex);
  if (!HasOutput)
    FileType = "obj";
  std::unique_ptr<ToolOutputFile> Out;
  SmallVector<char, 0> Discarded;
  raw_svector_ostream DiscardedOS(Discarded);
  if (HasOutput) {
    Out = GetOutputStream(OutputFilename);
    if (!Out)
      return 1;
  }

  std::unique_ptr<buffer_ostream> BOS;
  raw_pwrite_stream *OS = &DiscardedOS;
  if (Out)
    OS = &Out->os();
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
    if (Out && !Out->os().supportsSeeking()) {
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
          Argv0, reinterpret_cast<void *>(&llvm_ml_main)));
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
  if (Res == 0 && Out)
    Out->keep();
  return Res;
}

/// The object of \p Input. ML64.EXE writes it to the current directory; the
/// file that /Fo names gets the extension .obj, and it can be a directory.
static std::string getOutputFilename(const std::string &Input,
                                     const opt::Arg *OutputArg,
                                     const opt::ArgList &Args) {
  if (Args.hasArg(OPT_as_lex))
    return OutputArg ? OutputArg->getValue() : "-";
  const StringRef FileType = Args.getLastArgValue(OPT_filetype, "obj");
  SmallString<255> Name = sys::path::filename(Input);
  sys::path::replace_extension(Name, FileType);
  if (!OutputArg)
    return std::string(Name);
  SmallString<255> Output(OutputArg->getValue());
  if (Args.hasArg(OPT_filetype) || Output.empty() || Output == "-" ||
      Output == "/dev/null")
    return std::string(Output);
  if (sys::path::is_separator(Output.back()))
    Output += Name;
  else if (!sys::path::has_extension(Output))
    Output += ".obj";
  return std::string(Output);
}

/// ML-LINK: link \p Files (objects and libraries), without /c. The options are
/// those that ML64.EXE writes to its response file, in the same order.
/// The arguments for the linker, one on a line, in quotes where needed (Windows
/// rules: backslashes are doubled only before a quote).
static std::string getLinkerResponse(ArrayRef<std::string> Args) {
  std::string Text;
  for (StringRef Arg : Args) {
    if (!Arg.empty() && Arg.find_first_of(" \t\n\r\"") == StringRef::npos) {
      Text += Arg;
      Text += '\n';
      continue;
    }
    size_t Backslashes = 0;
    Text += '"';
    for (char C : Arg) {
      if (C == '"')
        Text.append(Backslashes + 1, '\\');
      Backslashes = C == '\\' ? Backslashes + 1 : 0;
      Text += C;
    }
    Text.append(Backslashes, '\\');
    Text += "\"\n";
  }
  return Text;
}

static int linkFiles(const char *Argv0, StringRef FirstInput,
                     ArrayRef<std::string> Files, const opt::ArgList &Args) {
  std::string Linker;
  auto Find = [&](StringRef Name, ArrayRef<StringRef> Paths = {}) {
    if (Linker.empty())
      if (ErrorOr<std::string> Path = sys::findProgramByName(Name, Paths))
        Linker = *Path;
  };
  if (const opt::Arg *A = Args.getLastArg(OPT_alternate_linker)) {
    Find(A->getValue());
  } else {
    const std::string Self = sys::fs::getMainExecutable(
        Argv0, reinterpret_cast<void *>(&llvm_ml_main));
    Find("lld-link", {sys::path::parent_path(Self)});
    Find("lld-link");
#ifdef _WIN32
    Find("link");
#endif
  }

  auto WithExtension = [](StringRef Name, StringRef Extension) {
    return (Name + (sys::path::has_extension(Name) ? "" : Extension)).str();
  };
  const std::string Stem = sys::path::stem(FirstInput).str();
  std::vector<std::string> LinkArgs = {Linker};
  if (Args.hasArg(OPT_no_logo))
    LinkArgs.push_back("/NOLOGO");
  if (Args.hasArg(OPT_codeview_info))
    LinkArgs.push_back("/DEBUG");
  if (const opt::Arg *A = Args.getLastArg(OPT_linker_map_file)) {
    StringRef Name = A->getValue();
    LinkArgs.push_back("/MAP:" +
                       WithExtension(Name.empty() ? StringRef(Stem) : Name,
                                     ".map"));
  }
  LinkArgs.push_back(
      "/OUT:" +
      WithExtension(Args.getLastArgValue(OPT_executable_file, Stem), ".exe"));
  if (const opt::Arg *A = Args.getLastArg(OPT_stacksize))
    LinkArgs.push_back(std::string("/STACK:0x") + A->getValue());
  llvm::append_range(LinkArgs, Files);
  llvm::append_range(LinkArgs, Args.getAllArgValues(OPT_link));

  // ML-LINK-ECHO: ML64.EXE gives the linker its arguments in a response file.
  // Without /nologo the linker prints the lines after its logo.
  SmallString<128> Response;
  FileRemover ResponseRemover;
  if (!Linker.empty() && !Args.hasArg(OPT_no_logo) &&
      !sys::fs::createTemporaryFile("mllink", "lnk", Response)) {
    ResponseRemover.setFile(Response);
    if (!sys::writeFileWithEncoding(
            Response, getLinkerResponse(ArrayRef(LinkArgs).drop_front()),
            sys::WEM_UTF16))
      LinkArgs = {Linker, ("@" + Twine(Response)).str()};
  }

  outs().flush();
  if (!Linker.empty()) {
    SmallVector<StringRef, 16> Refs(LinkArgs.begin(), LinkArgs.end());
    bool ExecutionFailed = false;
    const int Result =
        sys::ExecuteAndWait(Linker, Refs, /*Env=*/std::nullopt,
                            /*Redirects=*/{}, /*SecondsToWait=*/0,
                            /*MemoryLimit=*/0, /*ErrMsg=*/nullptr,
                            &ExecutionFailed);
    if (!ExecutionFailed)
      return Result;
  }
  printMessage("fatal error A1020:cannot find LINK.EXE");
  return -1;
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
    std::string Usage =
        llvm::formatv("{0} [ /options ] filelist [ /link linkoptions ]",
                      ProgName)
            .str();
    T.printHelp(outs(), Usage.c_str(), "LLVM MASM Assembler",
                /*ShowHidden=*/false);
    return 0;
  }
  if (ArgsArr.empty()) {
    outs() << "USAGE: " << ProgName << " [ /options ] file\n"
           << "Run \"" << ProgName << " /?\" or \"" << ProgName
           << " /help\" for more info.\n";
    return 0;
  }
  if (MissingArgCount) {
    printMessage(Twine("fatal error A1023:command-line option requires an "
                       "argument : ") +
                 ArgsArr[MissingArgIndex]);
    return 1;
  }

  // ML-UNKNOWN-OPTION: ML64.EXE warns about an option it does not know
  // (A4018, on stdout) and goes on, or about a value (A4008); under /WX the
  // warning fails the run; /W0 and /w silence it, also under /WX. A value that
  // is not a number, and a run left without a source file, are errors.
  const bool Is64Bit = GetTriple(ProgName, InputArgs).isArch64Bit();
  bool NoWarnings = false;
  if (const opt::Arg *A =
          InputArgs.getLastArg(OPT_warning_level, OPT_no_warnings))
    NoWarnings = A->getOption().matches(OPT_no_warnings) ||
                 StringRef(A->getValue()) == "0";
  bool Warned = false;
  auto Warn = [&](const Twine &Text) {
    if (NoWarnings)
      return;
    printMessage("warning " + Text);
    Warned = true;
  };
  auto WarnUnknownOption = [&](const Twine &Spelling) {
    Warn("A4018:invalid command-line option : " + Spelling);
  };
  // Returns false if the value is not a number.
  auto CheckNumber = [&](const opt::Arg *A, unsigned Radix,
                         function_ref<bool(unsigned)> IsValid) {
    const std::string Name = "/" + A->getOption().getName().str();
    unsigned Value;
    if (StringRef(A->getValue()).getAsInteger(Radix, Value)) {
      printMessage("fatal error A1013:invalid numerical command-line "
                   "argument : " +
                   Name);
      return false;
    }
    if (!IsValid(Value))
      Warn("A4008:invalid command-line option value, default is used : " +
           Name);
    return true;
  };

  MasmDebugInfoOptions DebugInfo;
  // The sources, and what /Fo says before each one; objects and libraries.
  std::vector<std::pair<std::string, const opt::Arg *>> Inputs;
  std::vector<std::string> LinkInputs;
  const opt::Arg *OutputArg = nullptr;
  for (const opt::Arg *Arg : InputArgs) {
    const StringRef V = Arg->getNumValues() ? Arg->getValue() : "";
    switch (Arg->getOption().getID()) {
    case OPT_error_report:
      if (V != "prompt" && V != "queue" && V != "send" && V != "none")
        WarnUnknownOption(Arg->getAsString(InputArgs));
      break;
    case OPT_file_hash:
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
      break;
    case OPT_UNKNOWN:
      WarnUnknownOption(Arg->getAsString(InputArgs));
      break;
    case OPT_uppercase_identifiers:
      if (Is64Bit)
        WarnUnknownOption(Arg->getAsString(InputArgs));
      break;
    case OPT_coff_object_file:
    case OPT_pascal_conventions:
    case OPT_c_conventions:
    case OPT_omf_object_file:
    case OPT_enable_m510_option:
      if (Is64Bit)
        WarnUnknownOption(Arg->getAsString(InputArgs));
      else if (Arg->getOption().getID() != OPT_coff_object_file)
        WithColor::warning(errs(), ProgName)
            << "ignoring unsupported '" << Arg->getOption().getName()
            << "' option\n";
      break;
    case OPT_warning_level:
      if (V.empty())
        WarnUnknownOption(Arg->getAsString(InputArgs));
      else if (!CheckNumber(Arg, 10, [](unsigned N) { return N <= 3; }))
        return 1;
      break;
    case OPT_structure_packing:
      if (!V.empty() && !CheckNumber(Arg, 10, [](unsigned N) {
            return isPowerOf2_32(N) && N <= 16;
          }))
        return 1;
      break;
    case OPT_listing_width:
      if (!CheckNumber(Arg, 10, [](unsigned N) {
            return N == 0 || (N >= 60 && N <= 255);
          }))
        return 1;
      break;
    case OPT_listing_page_length:
      if (!CheckNumber(Arg, 10, [](unsigned N) {
            return N == 0 || (N >= 10 && N <= 255);
          }))
        return 1;
      break;
    case OPT_stacksize:
      if (!CheckNumber(Arg, 16, [](unsigned) { return true; }))
        return 1;
      break;
    case OPT_code_listing_file:
      // ML-LISTING: never silent, a build may look for the file.
      WithColor::warning(errs(), ProgName)
          << "/Fl is not supported: no listing file is written (the offsets "
             "and machine code of the source lines, and the tables of the "
             "symbols, segments and structures)\n";
      break;
    case OPT_source_browser_file:
    case OPT_extended_source_browser_file:
      WithColor::error(errs(), ProgName)
          << "/" << Arg->getOption().getName()
          << " is not supported: this tool cannot write browse information "
             "(.sbr)\n";
      return 1;
    case OPT_output_file:
      OutputArg = Arg;
      break;
    case OPT_assembly_file:
      Inputs.emplace_back(V.str(), OutputArg);
      break;
    case OPT_INPUT: {
      const std::string Name = Arg->getAsString(InputArgs);
      // A '/name' that is not a file is an option ML64.EXE does not know.
      // (ML64.EXE reads every '/name' as an option; an existing file is kept
      // as input here so that absolute paths work on hosts where they start
      // with '/'.)
      const StringRef Extension = sys::path::extension(Name);
      if (Name.size() > 1 && Name[0] == '/' &&
          !sys::fs::is_regular_file(Name))
        WarnUnknownOption(Name);
      else if (Extension.equals_insensitive(".obj") ||
               Extension.equals_insensitive(".lib"))
        LinkInputs.push_back(Name);
      else
        Inputs.emplace_back(Name, OutputArg);
      break;
    }
    default:
      break;
    }
  }

  if (Warned && InputArgs.hasArg(OPT_fatal_warnings))
    return 1;
  // Our own options for the output, and one to standard output, are never
  // those of a program to link.
  const bool Links = !InputArgs.hasArg(
      OPT_assemble_only, OPT_parse_only, OPT_output_preprocessed, OPT_as_lex,
      OPT_filetype);
  if (Inputs.empty() && (LinkInputs.empty() || !Links)) {
    printMessage("fatal error A1017:missing source filename");
    return 1;
  }

  std::vector<std::string> LinkFiles;
  bool WritesFiles = true;
  int Result = 0;
  // ML-ORDER: ML64.EXE 14.51 assembles the last file first, goes on after a file
  // with errors, and links in the order of the command line.
  for (const auto &[Input, PreviousOutput] : llvm::reverse(Inputs)) {
    // (ML64.EXE does not use a /Fo after the only source.)
    const std::string Output = getOutputFilename(
        Input, Inputs.size() == 1 ? OutputArg : PreviousOutput, InputArgs);
    if (int Res = assembleFile(ProgName, Argv[0], Input, Output, DebugInfo,
                               InputArgs))
      Result = Res;
    WritesFiles &= Output != "-";
    LinkFiles.push_back(Output);
  }
  if (Result || !Links || !WritesFiles)
    return Result;
  std::reverse(LinkFiles.begin(), LinkFiles.end());
  llvm::append_range(LinkFiles, LinkInputs);
  return linkFiles(Argv[0], Inputs.empty() ? LinkInputs[0] : Inputs[0].first,
                   LinkFiles, InputArgs);
}
