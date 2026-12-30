//===- COFFMasmParser.cpp - COFF MASM Assembly Parser ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/MC/MCAsmMacro.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCObjectStreamer.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParserExtension.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCSectionCOFF.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbolCOFF.h"
#include "llvm/MC/MCWinEH.h"
#include "llvm/MC/SectionKind.h"
#include "llvm/Support/SMLoc.h"
#include <cstdint>

using namespace llvm;

namespace {

class COFFMasmParser : public MCAsmParserExtension {
  template <bool (COFFMasmParser::*HandlerMethod)(StringRef, SMLoc)>
  void addDirectiveHandler(StringRef Directive) {
    MCAsmParser::ExtensionDirectiveHandler Handler =
        std::make_pair(this, HandleDirective<COFFMasmParser, HandlerMethod>);
    getParser().addDirectiveHandler(Directive, Handler);
  }

  bool parseSectionSwitch(StringRef SectionName, unsigned Characteristics);

  bool parseSectionSwitch(StringRef SectionName, unsigned Characteristics,
                          StringRef COMDATSymName, COFF::COMDATType Type,
                          Align Alignment);

  bool parseDirectiveProc(StringRef, SMLoc);
  bool parseDirectiveEndProc(StringRef, SMLoc);
  bool parseDirectiveSegment(StringRef, SMLoc);
  bool parseDirectiveSegmentEnd(StringRef, SMLoc);
  bool parseDirectiveIncludelib(StringRef, SMLoc);
  bool parseDirectiveOption(StringRef, SMLoc);
  bool parseDirectiveModel(StringRef, SMLoc);
  void addImplicitSections();
  bool parseDirectiveProcessor(StringRef, SMLoc);

  bool parseDirectiveAlias(StringRef, SMLoc);

  bool parseSEHDirectiveAllocStack(StringRef, SMLoc);
  bool parseSEHDirectiveFreeStack(StringRef, SMLoc);
  bool parseSEHDirectiveEndProlog(StringRef, SMLoc);
  bool parseSEHDirectiveBeginEpilog(StringRef, SMLoc);
  bool parseSEHDirectiveEndEpilog(StringRef, SMLoc);

  /// Check that we are inside a PROC FRAME.
  bool ensureInsideFrame(SMLoc Loc);
  /// Check that we are in the prolog (before .endprolog).
  bool ensureInProlog(SMLoc Loc);
  /// Check that we are inside a .beginepilog/.endepilog block.
  bool ensureInEpilog(SMLoc Loc);

  bool IgnoreDirective(StringRef, SMLoc) {
    while (!getLexer().is(AsmToken::EndOfStatement)) {
      Lex();
    }
    return false;
  }

  void Initialize(MCAsmParser &Parser) override {
    // Call the base implementation.
    MCAsmParserExtension::Initialize(Parser);

    // ML64.EXE: _TEXT and _DATA are in every object file.
    if (getContext().getTargetTriple().isArch64Bit())
      addImplicitSections();

    // x64 directives
    addDirectiveHandler<&COFFMasmParser::parseSEHDirectiveAllocStack>(
        ".allocstack");
    addDirectiveHandler<&COFFMasmParser::parseSEHDirectiveFreeStack>(
        ".freestack");
    addDirectiveHandler<&COFFMasmParser::parseSEHDirectiveEndProlog>(
        ".endprolog");
    addDirectiveHandler<&COFFMasmParser::parseSEHDirectiveBeginEpilog>(
        ".beginepilog");
    addDirectiveHandler<&COFFMasmParser::parseSEHDirectiveEndEpilog>(
        ".endepilog");

    // Code label directives
    // label (MasmParser)
    // org

    // Conditional control flow directives
    // .break
    // .continue
    // .else
    // .elseif
    // .endif
    // .endw
    // .if
    // .repeat
    // .until
    // .untilcxz
    // .while

    // Data allocation directives
    // align
    // even
    // mmword
    // tbyte
    // xmmword
    // ymmword

    // Listing control directives
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".cref");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".list");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".listall");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".listif");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".listmacro");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".listmacroall");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".nocref");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".nolist");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".nolistif");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".nolistmacro");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>("page");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>("subtitle");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>("subttl");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".tfcond");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>("title");

    // Macro directives
    // goto

    // Miscellaneous directives
    addDirectiveHandler<&COFFMasmParser::parseDirectiveAlias>("alias");
    // assume
    // .fpo
    addDirectiveHandler<&COFFMasmParser::parseDirectiveIncludelib>(
        "includelib");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveOption>("option");
    // popcontext
    // pushcontext
    // .safeseh

    // Procedure directives
    addDirectiveHandler<&COFFMasmParser::parseDirectiveEndProc>("endp");
    // invoke (32-bit only)
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProc>("proc");
    // proto (MasmParser)

    // Processor directives; all instructions are available always
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".386");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".386p");
    addDirectiveHandler<&COFFMasmParser::IgnoreDirective>(".387");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".486");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".486p");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".586");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".586p");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".686");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".686p");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".k3d");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".mmx");
    addDirectiveHandler<&COFFMasmParser::parseDirectiveProcessor>(".xmm");

    // Scope directives
    // comm
    // externdef (MasmParser)

    // Segment directives
    // .alpha (32-bit only, order segments alphabetically)
    // .dosseg (32-bit only, order segments in DOS convention)
    // .seq (32-bit only, order segments sequentially)
    addDirectiveHandler<&COFFMasmParser::parseDirectiveSegmentEnd>("ends");
    // group (32-bit only)
    addDirectiveHandler<&COFFMasmParser::parseDirectiveSegment>("segment");

    // Simplified segment directives
    addDirectiveHandler<&COFFMasmParser::parseSectionDirectiveCode>(".code");
    addDirectiveHandler<&COFFMasmParser::parseSectionDirectiveConstData>(
        ".const");
    addDirectiveHandler<&COFFMasmParser::parseSectionDirectiveInitializedData>(
        ".data");
    addDirectiveHandler<
        &COFFMasmParser::parseSectionDirectiveUninitializedData>(".data?");
    // .exit
    // .fardata
    // .fardata?
    addDirectiveHandler<&COFFMasmParser::parseDirectiveModel>(".model");
    // .stack
    // .startup

    // String directives, written <name> <directive> <params>
    // catstr (equivalent to <name> TEXTEQU <params>)
    // instr (equivalent to <name> = @InStr(<params>))
    // sizestr (equivalent to <name> = @SizeStr(<params>))
    // substr (equivalent to <name> TEXTEQU @SubStr(<params>))

    // Structure and record directives
    // record (MasmParser)
    // typedef (MasmParser)
  }

  // ML64.EXE section names: .code = _TEXT -> .text$mn, .data = _DATA ->
  // .data, .const = CONST -> .rdata, .data? = _BSS -> .bss.
  bool parseSectionDirectiveCode(StringRef, SMLoc) {
    return parseSectionSwitch(".text$mn", COFF::IMAGE_SCN_CNT_CODE |
                                              COFF::IMAGE_SCN_MEM_EXECUTE |
                                              COFF::IMAGE_SCN_MEM_READ);
  }

  bool parseSectionDirectiveConstData(StringRef, SMLoc) {
    return parseSectionSwitch(".rdata", COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                                            COFF::IMAGE_SCN_MEM_READ);
  }

  bool parseSectionDirectiveInitializedData(StringRef, SMLoc) {
    return parseSectionSwitch(".data", COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                                           COFF::IMAGE_SCN_MEM_READ |
                                           COFF::IMAGE_SCN_MEM_WRITE);
  }

  bool parseSectionDirectiveUninitializedData(StringRef, SMLoc) {
    return parseSectionSwitch(".bss", COFF::IMAGE_SCN_CNT_UNINITIALIZED_DATA |
                                          COFF::IMAGE_SCN_MEM_READ |
                                          COFF::IMAGE_SCN_MEM_WRITE);
  }

  /// Stack of active procedure definitions.
  SmallVector<StringRef, 1> CurrentProcedures;
  SmallVector<MCSymbol *, 1> CurrentProcSymbols;
  SmallVector<bool, 1> CurrentProceduresFramed;

  /// Whether .386 is the last of the processor directives before .MODEL: then
  /// the simplified segments have the alignment DWORD and not PARA.
  bool Is386 = false;
  bool HasModel = false;

  /// Open SEGMENTs, innermost last, and the name each takes (none: any name).
  SmallVector<MCSection *, 2> OpenSegments;
  SmallVector<StringRef, 2> OpenSegmentNames;

  /// /Gy: the COMDAT section of the open outermost procedure, and the section
  /// it stands for.
  MCSection *ProcSection = nullptr;
  MCSection *ProcParentSection = nullptr;

  void enterProcSection(const MCSymbol *Proc);
  void leaveProcSection();

public:
  COFFMasmParser() = default;
};

} // end anonymous namespace.

bool COFFMasmParser::parseSectionSwitch(StringRef SectionName,
                                        unsigned Characteristics) {
  return parseSectionSwitch(SectionName, Characteristics, "",
                            (COFF::COMDATType)0, Align(Is386 ? 4 : 16));
}

bool COFFMasmParser::parseDirectiveProcessor(StringRef Directive, SMLoc Loc) {
  if (!HasModel && getParser().getContext().getTargetTriple().isX86_32())
    Is386 = Directive.equals_insensitive(".386");
  return IgnoreDirective(Directive, Loc);
}

bool COFFMasmParser::parseSectionSwitch(StringRef SectionName,
                                        unsigned Characteristics,
                                        StringRef COMDATSymName,
                                        COFF::COMDATType Type,
                                        Align Alignment) {
  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("unexpected token in section switching directive");
  Lex();

  MCSection *Section = getContext().getCOFFSection(SectionName, Characteristics,
                                                   COMDATSymName, Type);
  Section->setAlignment(Alignment);
  getStreamer().switchSection(Section);
  // A simplified segment directive (.code, .data, ...) closes the open
  // segments and opens its own.
  OpenSegments.assign(1, Section);
  OpenSegmentNames.assign(
      1, StringSwitch<StringRef>(SectionName)
             .Case(".data", "_DATA")
             .Case(".text$mn", "_TEXT")
             .Default(StringRef()));

  return false;
}

bool COFFMasmParser::parseDirectiveSegment(StringRef Directive, SMLoc Loc) {
  StringRef SegmentName;
  if (!getLexer().is(AsmToken::Identifier))
    return TokError("expected identifier in directive");
  SegmentName = getTok().getIdentifier();
  Lex();

  StringRef SectionName = SegmentName;
  SmallVector<char, 247> SectionNameVector;

  // ML64.EXE maps the predefined segments, and their grouped forms with a
  // '$' suffix, onto the conventional COFF sections (case-insensitively):
  //   _TEXT[$x] -> .text$mn[$x]   _DATA[$x] -> .data[$x]
  //   CONST[$x] -> .rdata[$x]     _BSS[$x]  -> .bss[$x]
  // Any other segment name is used as the section name.
  StringRef Class;
  bool Uninitialized = false;
  // "obsolete" according to the documentation, but still supported.
  bool Readonly = false;
  bool IsPredefined = false;
  {
    size_t Dollar = SegmentName.find('$');
    StringRef Base = SegmentName.take_front(Dollar);
    StringRef Suffix = SegmentName.drop_front(Base.size());
    StringRef Mapped;
    if (Base.equals_insensitive("_TEXT")) {
      Mapped = ".text$mn";
      Class = "CODE";
    } else if (Base.equals_insensitive("_DATA")) {
      Mapped = ".data";
    } else if (Base.equals_insensitive("CONST")) {
      Mapped = ".rdata";
      Readonly = true;
    } else if (Base.equals_insensitive("_BSS")) {
      Mapped = ".bss";
      Uninitialized = true;
    }
    if (!Mapped.empty())
      SectionName = (Mapped + Suffix).toStringRef(SectionNameVector);
    IsPredefined = !Mapped.empty() && Suffix.empty();
  }

  // Parse all options to end of statement.
  // Alignment defaults to PARA if unspecified (the predefined segments: that
  // of the simplified segments).
  const int64_t PredefinedAlignment = Is386 ? 4 : 16;
  int64_t Alignment = IsPredefined ? PredefinedAlignment : 16;
  SMLoc AlignmentLoc;
  // Default flags are used only if no characteristics are set.
  bool DefaultCharacteristics = true;
  unsigned Flags = 0;
  while (getLexer().isNot(AsmToken::EndOfStatement)) {
    switch (getTok().getKind()) {
    default:
      break;
    case AsmToken::String: {
      // Class identifier; overrides Kind.
      Class = getTok().getStringContents();
      Lex();
      break;
    }
    case AsmToken::Identifier: {
      SMLoc KeywordLoc = getTok().getLoc();
      StringRef Keyword;
      if (getParser().parseIdentifier(Keyword)) {
        llvm_unreachable("failed to parse identifier at an identifier token");
      }
      if (StringSwitch<bool>(Keyword.lower())
              .Cases({"byte", "word", "dword", "para", "page", "align"}, true)
              .Default(false))
        AlignmentLoc = KeywordLoc;
      if (Keyword.equals_insensitive("byte")) {
        Alignment = 1;
      } else if (Keyword.equals_insensitive("word")) {
        Alignment = 2;
      } else if (Keyword.equals_insensitive("dword")) {
        Alignment = 4;
      } else if (Keyword.equals_insensitive("para")) {
        Alignment = 16;
      } else if (Keyword.equals_insensitive("page")) {
        Alignment = 256;
      } else if (Keyword.equals_insensitive("align")) {
        if (getParser().parseToken(AsmToken::LParen) ||
            getParser().parseIntToken(Alignment,
                                      "Expected integer alignment") ||
            getParser().parseToken(AsmToken::RParen)) {
          return Error(getTok().getLoc(),
                       "Expected (n) following ALIGN in SEGMENT directive");
        }
        if (!isPowerOf2_64(Alignment) || Alignment > 8192) {
          return Error(KeywordLoc,
                       "ALIGN argument must be a power of 2 from 1 to 8192");
        }
      } else if (Keyword.equals_insensitive("alias")) {
        if (getParser().parseToken(AsmToken::LParen) ||
            !getTok().is(AsmToken::String))
          return Error(
              getTok().getLoc(),
              "Expected (string) following ALIAS in SEGMENT directive");
        SectionName = getTok().getStringContents();
        Lex();
        if (getParser().parseToken(AsmToken::RParen))
          return Error(
              getTok().getLoc(),
              "Expected (string) following ALIAS in SEGMENT directive");
      } else if (Keyword.equals_insensitive("readonly")) {
        Readonly = true;
      } else if (StringSwitch<bool>(Keyword.lower())
                     .Cases({"public", "private", "stack", "common", "memory",
                             "use16", "use32", "flat"},
                            true)
                     .Default(false)) {
        // The combine type and the size: nothing in COFF.
      } else {
        unsigned Characteristic =
            StringSwitch<unsigned>(Keyword)
                .CaseLower("info", COFF::IMAGE_SCN_LNK_INFO)
                .CaseLower("read", COFF::IMAGE_SCN_MEM_READ)
                .CaseLower("write", COFF::IMAGE_SCN_MEM_WRITE)
                .CaseLower("execute", COFF::IMAGE_SCN_MEM_EXECUTE)
                .CaseLower("shared", COFF::IMAGE_SCN_MEM_SHARED)
                .CaseLower("nopage", COFF::IMAGE_SCN_MEM_NOT_PAGED)
                .CaseLower("nocache", COFF::IMAGE_SCN_MEM_NOT_CACHED)
                .CaseLower("discard", COFF::IMAGE_SCN_MEM_DISCARDABLE)
                .Default(-1);
        if (Characteristic == static_cast<unsigned>(-1)) {
          return Error(KeywordLoc,
                       "Expected characteristic in SEGMENT directive; found '" +
                           Keyword + "'");
        }
        Flags |= Characteristic;
        DefaultCharacteristics = false;
      }
    }
    }
  }

  SectionKind Kind = StringSwitch<SectionKind>(Class)
                         .CaseLower("data", SectionKind::getData())
                         .CaseLower("code", SectionKind::getText())
                         .CaseLower("const", SectionKind::getReadOnly())
                         .Default(SectionKind::getData());
  if (Kind.isText()) {
    if (DefaultCharacteristics) {
      Flags |= COFF::IMAGE_SCN_MEM_EXECUTE | COFF::IMAGE_SCN_MEM_READ;
    }
    Flags |= COFF::IMAGE_SCN_CNT_CODE;
  } else {
    if (DefaultCharacteristics) {
      Flags |= COFF::IMAGE_SCN_MEM_READ | COFF::IMAGE_SCN_MEM_WRITE;
    }
    Flags |= Uninitialized ? COFF::IMAGE_SCN_CNT_UNINITIALIZED_DATA
                           : COFF::IMAGE_SCN_CNT_INITIALIZED_DATA;
  }
  if (Readonly) {
    Flags &= ~COFF::IMAGE_SCN_MEM_WRITE;
  }

  // ML.EXE: the predefined segments keep their alignment.
  if (IsPredefined && AlignmentLoc.isValid() &&
      Alignment != PredefinedAlignment) {
    getParser().printError(AlignmentLoc,
                           "A2015:segment attributes cannot change : Alignment");
    Alignment = PredefinedAlignment;
  }
  MCSection *Section = getContext().getCOFFSection(SectionName, Flags, "",
                                                   (COFF::COMDATType)(0));
  if (Alignment != 0) {
    Section->setAlignment(Align(Alignment));
  }
  getStreamer().switchSection(Section);
  OpenSegments.push_back(Section);
  OpenSegmentNames.push_back(SegmentName);
  return false;
}

/// parseDirectiveSegmentEnd
///  ::= identifier "ends"
bool COFFMasmParser::parseDirectiveSegmentEnd(StringRef Directive, SMLoc Loc) {
  StringRef SegmentName;
  if (!getLexer().is(AsmToken::Identifier))
    return TokError("expected identifier in directive");
  SegmentName = getTok().getIdentifier();
  const SMLoc NameLoc = getTok().getLoc();
  Lex();

  // ML64.EXE: only the innermost open segment's name ends one; else A1010, fatal.
  const StringRef OpenName =
      OpenSegmentNames.empty() ? StringRef() : OpenSegmentNames.back();
  if (getParser().isParsingMasm() &&
      (OpenSegments.empty() ||
       (!OpenName.empty() && !OpenName.equals_insensitive(SegmentName)))) {
    getParser().printError(NameLoc, "A1010:unmatched block nesting : " +
                                  SegmentName.str());
    return true;
  }

  // Segments nest: ENDS returns to the enclosing open segment (code after
  // 'CONST SEGMENT ... CONST ENDS' inside a PROC continues in the code
  // segment, as with ML64.EXE).
  if (!OpenSegments.empty())
    OpenSegments.pop_back();
  if (!OpenSegmentNames.empty())
    OpenSegmentNames.pop_back();
  if (!OpenSegments.empty())
    getStreamer().switchSection(OpenSegments.back());
  return false;
}

/// parseDirectiveIncludelib
///  ::= "includelib" identifier
bool COFFMasmParser::parseDirectiveIncludelib(StringRef Directive, SMLoc Loc) {
  StringRef Lib;
  if (getParser().parseIdentifier(Lib))
    return TokError("expected identifier in includelib directive");

  getStreamer().pushSection();
  getStreamer().switchSection(getContext().getCOFFSection(
      ".drectve", COFF::IMAGE_SCN_LNK_INFO | COFF::IMAGE_SCN_LNK_REMOVE));
  getStreamer().emitBytes("/DEFAULTLIB:");
  getStreamer().emitBytes(Lib);
  getStreamer().emitBytes(" ");
  getStreamer().popSection();
  return false;
}

/// parseDirectiveOption
///  ::= "option" option-list
bool COFFMasmParser::parseDirectiveOption(StringRef Directive, SMLoc Loc) {
  auto parseOption = [&]() -> bool {
    StringRef Option;
    const SMLoc OptionLoc = getTok().getLoc();
    if (getParser().parseIdentifier(Option))
      return TokError("expected identifier for option name");
    bool Found;
    if (getParser().parseMasmOption(Option, Found))
      return true;
    if (!Found)
      return Error(OptionLoc,
                   "OPTION '" + Option + "' is currently unsupported");
    return false;
  };

  if (parseMany(parseOption))
    return addErrorSuffix(" in OPTION directive");
  return false;
}

/// parseDirectiveModel
///  ::= ".model" memory-model [, language] [, stack]
/// The memory model itself is of no interest: it is always FLAT.
bool COFFMasmParser::parseDirectiveModel(StringRef Directive, SMLoc Loc) {
  HasModel = true;
  if (getParser().parseMasmModel())
    return addErrorSuffix(" in .MODEL directive");
  // ML.EXE: the simplified segments _TEXT and _DATA are in the object file
  // also when empty.
  addImplicitSections();
  return false;
}

/// _TEXT (.code) and _DATA (.data), which ML.EXE (after .MODEL) and ML64.EXE
/// write also when they are empty.
void COFFMasmParser::addImplicitSections() {
  for (auto [Name, Characteristics] :
       {std::pair<StringRef, unsigned>(
            ".text$mn", COFF::IMAGE_SCN_CNT_CODE | COFF::IMAGE_SCN_MEM_EXECUTE |
                            COFF::IMAGE_SCN_MEM_READ),
        std::pair<StringRef, unsigned>(
            ".data", COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                         COFF::IMAGE_SCN_MEM_READ | COFF::IMAGE_SCN_MEM_WRITE)}) {
    MCSection *Section = getContext().getCOFFSection(Name, Characteristics);
    // (As the simplified segment directive would.)
    if (!Section->isRegistered())
      Section->setAlignment(Align(Is386 ? 4 : 16));
    getParser().noteMasmImplicitSection(Section);
  }
}

/// With /Gy ML64.EXE puts each procedure into a section of its own, with the
/// name and the flags of the current one, so that the linker can drop it.
void COFFMasmParser::enterProcSection(const MCSymbol *Proc) {
  auto *Parent =
      static_cast<MCSectionCOFF *>(getStreamer().getCurrentSection().first);
  if (!getContext().getTargetOptions().X86MasmFunctionSections ||
      !CurrentProcedures.empty() || Proc->isDefined())
    return;
  ProcParentSection = Parent;
  ProcSection = getContext().getCOFFSection(
      Parent->getName(),
      Parent->getCharacteristics() | COFF::IMAGE_SCN_LNK_COMDAT,
      Proc->getName(), COFF::IMAGE_COMDAT_SELECT_NODUPLICATES);
  ProcSection->setAlignment(Parent->getAlign());
  OpenSegments.push_back(ProcSection);
  OpenSegmentNames.push_back(OpenSegmentNames.back());
  getStreamer().switchSection(ProcSection);
}

/// Continue in the section the outermost procedure started in, unless the
/// procedure left its own.
void COFFMasmParser::leaveProcSection() {
  if (!ProcSection || !CurrentProcedures.empty())
    return;
  if (!OpenSegments.empty() && OpenSegments.back() == ProcSection) {
    OpenSegments.pop_back();
    OpenSegmentNames.pop_back();
  }
  if (getStreamer().getCurrentSection().first == ProcSection)
    getStreamer().switchSection(ProcParentSection);
  ProcSection = ProcParentSection = nullptr;
}

/// parseDirectiveProc
///  ::= label "proc" [distance] [language] [visibility] [<prologuearg>]
///          ["frame"] ["uses" registers] [parameters]
///          statements
///      label "endproc"
/// MasmParser knows the parameters and generates prologue and epilogue.
bool COFFMasmParser::parseDirectiveProc(StringRef Directive, SMLoc Loc) {
  if (!getStreamer().getCurrentFragment())
    return Error(getTok().getLoc(), "expected section directive");

  MCAsmParser::MasmProcInfo Info;
  if (getParser().parseMasmProc(Info, Loc))
    return true;

  // ML.EXE: a name defined already opens no procedure.
  if (Info.Sym->isDefined() && !Info.Sym->isVariable())
    return Error(Loc, "A2005:symbol redefinition : " + Info.Name);

  // A simple function, external unless it is PRIVATE.
  MCSymbol *Sym = Info.Sym;
  auto *COFFSym = static_cast<MCSymbolCOFF *>(Sym);
  if (!Info.Private)
    COFFSym->setExternal(true);
  COFFSym->setType(COFF::IMAGE_SYM_DTYPE_FUNCTION
                   << COFF::SCT_COMPLEX_TYPE_SHIFT);

  if (Info.Export) {
    getStreamer().pushSection();
    getStreamer().switchSection(getContext().getCOFFSection(
        ".drectve", COFF::IMAGE_SCN_LNK_INFO | COFF::IMAGE_SCN_LNK_REMOVE));
    getStreamer().emitBytes("/EXPORT:");
    getStreamer().emitBytes(Sym->getName());
    getStreamer().emitBytes(" ");
    getStreamer().popSection();
  }

  enterProcSection(Sym);

  if (Info.Frame) {
    getStreamer().emitWinCFIStartProc(Sym, Loc);
    if (!Info.Handler.empty())
      getStreamer().emitWinEHHandler(getContext().parseSymbol(Info.Handler),
                                     /*Unwind=*/true, /*Except=*/true, Loc);
  }
  getStreamer().emitLabel(Sym, Loc);
  getParser().noteMasmProcStart(Sym, Loc);

  CurrentProcSymbols.push_back(Sym);
  CurrentProcedures.push_back(Info.Name);
  CurrentProceduresFramed.push_back(Info.Frame);
  return false;
}

bool COFFMasmParser::parseDirectiveEndProc(StringRef Directive, SMLoc Loc) {
  StringRef Label;
  SMLoc LabelLoc = getTok().getLoc();
  if (getParser().parseIdentifier(Label))
    return Error(LabelLoc, "expected identifier for procedure end");

  // ML.EXE: the name of a type cannot end a procedure.
  AsmTypeInfo TypeInfo;
  if (!getParser().lookUpType(Label, TypeInfo))
    return Error(Loc, "A2008:syntax error : " + Directive);
  if (CurrentProcedures.empty())
    return Error(Loc, "A1010:unmatched block nesting : " + Label);
  else if (!CurrentProcedures.back().equals_insensitive(Label))
    return Error(LabelLoc, "A1010:unmatched block nesting : " + Label);

  if (CurrentProceduresFramed.back()) {
    MCStreamer &S = getStreamer();
    // ML64.EXE: FRAME needs the end of the prolog.
    if (!S.getWinFrameInfos().empty() &&
        !S.getWinFrameInfos().back()->PrologEnd)
      getParser().printError(Loc, "A2220:Missing .ENDPROLOG");
    // ML64.EXE without /unwindv3: a .beginepilog still open at ENDP starts an
    // epilog that runs to the end of the procedure, whose last instruction is
    // the (1-byte) terminator. It is encoded as an UNWIND_INFO version 2 epilog
    // code, so mark the procedure as v2 and end the epilog at that terminator.
    if (S.isInEpilogCFI() && S.getDefaultWinCFIUnwindVersion() < 3) {
      MCContext &Ctx = getContext();
      WinEH::FrameInfo::Epilog *Epilog = S.getCurrentWinEpilog();
      S.emitWinCFIUnwindVersion(2, Loc);
      Epilog->UnwindV2Start = Epilog->Start;
      MCSymbol *ProcEnd = Ctx.createTempSymbol();
      S.emitLabel(ProcEnd);
      S.emitWinCFIEndEpilogue(Loc);
      // Epilog->End labels the terminator, one byte before ENDP. It must be a
      // real label (Win64EH folds End - Start before layout, which does not
      // expand a section-relative variable), so place it inside the fragment
      // that ENDP ends; textual output keeps an assignment.
      MCSymbol *LastInst = Ctx.createTempSymbol();
      MCFragment *F = ProcEnd->getFragment();
      if (S.getAssemblerPtr() && F && ProcEnd->getOffset() > 0)
        static_cast<MCObjectStreamer &>(S).emitLabelAtPos(
            LastInst, Loc, *F, ProcEnd->getOffset() - 1);
      else
        S.emitAssignment(LastInst, MCBinaryExpr::createSub(
                                       MCSymbolRefExpr::create(ProcEnd, Ctx),
                                       MCConstantExpr::create(1, Ctx), Ctx));
      Epilog->End = LastInst;
    }
    S.emitWinCFIEndProc(Loc);
  }
  getParser().noteMasmProcEnd();
  if (getContext().getTargetOptions().X86MasmEncoding) {
    // ML64.EXE: an empty procedure does not have the type of a function.
    MCSymbol *Start = CurrentProcSymbols.back();
    MCSymbol *End = getContext().createTempSymbol();
    int64_t Size;
    getStreamer().emitLabel(End);
    if (MCBinaryExpr::createSub(MCSymbolRefExpr::create(End, getContext()),
                                MCSymbolRefExpr::create(Start, getContext()),
                                getContext())
            ->evaluateAsAbsolute(Size, getStreamer().getAssemblerPtr()) &&
        !Size)
      static_cast<MCSymbolCOFF *>(Start)->setType(0);
  }
  CurrentProcSymbols.pop_back();
  CurrentProcedures.pop_back();
  CurrentProceduresFramed.pop_back();
  leaveProcSection();
  return false;
}

bool COFFMasmParser::parseDirectiveAlias(StringRef Directive, SMLoc Loc) {
  std::string AliasName, ActualName;
  if (getTok().isNot(AsmToken::Less) ||
      getParser().parseAngleBracketString(AliasName))
    return Error(getTok().getLoc(), "expected <aliasName>");
  if (getParser().parseToken(AsmToken::Equal))
    return addErrorSuffix(" in " + Directive + " directive");
  if (getTok().isNot(AsmToken::Less) ||
      getParser().parseAngleBracketString(ActualName))
    return Error(getTok().getLoc(), "expected <actualName>");

  MCSymbol *Alias = getContext().parseSymbol(AliasName);
  MCSymbol *Actual = getContext().parseSymbol(ActualName);

  getStreamer().emitWeakReference(Alias, Actual);

  return false;
}

bool COFFMasmParser::ensureInsideFrame(SMLoc Loc) {
  if (CurrentProceduresFramed.empty() || !CurrentProceduresFramed.back()) {
    return Error(Loc,
                 "Missing Frame in proc, no unwind code will be generated.");
  }
  return false;
}

bool COFFMasmParser::ensureInProlog(SMLoc Loc) {
  if (ensureInsideFrame(Loc))
    return true;
  if (getStreamer().isWinCFIPrologEnded()) {
    return Error(Loc, "prolog directive must be used inside a prolog");
  }
  return false;
}

bool COFFMasmParser::ensureInEpilog(SMLoc Loc) {
  if (ensureInsideFrame(Loc))
    return true;
  if (!getStreamer().isInEpilogCFI()) {
    return Error(Loc, "epilog directive must be used inside an epilog");
  }
  return false;
}

bool COFFMasmParser::parseSEHDirectiveAllocStack(StringRef /*Directive*/,
                                                 SMLoc Loc) {
  if (unsigned State = getParser().checkMasmUnwindContext(Loc))
    return State == 2;
  if (ensureInProlog(Loc))
    return true;
  int64_t Size;
  SMLoc SizeLoc = getTok().getLoc();
  if (getParser().parseAbsoluteExpression(Size))
    return Error(SizeLoc, "expected integer size");
  if (Size < 0)
    return Error(SizeLoc, "stack size must be non-negative");
  if (Size % 8 != 0)
    return Error(SizeLoc, "stack size must be a multiple of 8");
  getStreamer().emitWinCFIAllocStack(static_cast<unsigned>(Size), Loc);
  return false;
}

bool COFFMasmParser::parseSEHDirectiveFreeStack(StringRef /*Directive*/,
                                                SMLoc Loc) {
  if (unsigned State = getParser().checkMasmUnwindContext(Loc))
    return State == 2;
  if (ensureInEpilog(Loc))
    return true;
  int64_t Size;
  SMLoc SizeLoc = getTok().getLoc();
  if (getParser().parseAbsoluteExpression(Size))
    return Error(SizeLoc, "expected integer size");
  if (Size < 0)
    return Error(SizeLoc, "stack size must be non-negative");
  if (Size % 8 != 0)
    return Error(SizeLoc, "stack size must be a multiple of 8");
  getStreamer().emitWinCFIAllocStack(static_cast<unsigned>(Size), Loc);
  return false;
}

bool COFFMasmParser::parseSEHDirectiveEndProlog(StringRef /*Directive*/,
                                                SMLoc Loc) {
  if (unsigned State = getParser().checkMasmUnwindContext(Loc))
    return State == 2;
  if (ensureInsideFrame(Loc))
    return true;
  getStreamer().emitWinCFIEndProlog(Loc);
  getParser().noteMasmProcPrologEnd();
  return false;
}

bool COFFMasmParser::parseSEHDirectiveBeginEpilog(StringRef /*Directive*/,
                                                  SMLoc Loc) {
  if (unsigned State = getParser().checkMasmUnwindContext(Loc))
    return State == 2;
  if (ensureInsideFrame(Loc))
    return true;
  // .beginepilog is only valid after the prolog has ended (.endprolog) and
  // when not already inside an epilog (i.e. after a prior .endepilog).
  if (!getStreamer().isWinCFIPrologEnded() || getStreamer().isInEpilogCFI()) {
    return Error(Loc, ".beginepilog must come after .endprolog or .endepilog");
  }
  getStreamer().emitWinCFIBeginEpilogue(Loc);
  return false;
}

bool COFFMasmParser::parseSEHDirectiveEndEpilog(StringRef /*Directive*/,
                                                SMLoc Loc) {
  if (unsigned State = getParser().checkMasmUnwindContext(Loc))
    return State == 2;
  if (ensureInEpilog(Loc))
    return true;
  getStreamer().emitWinCFIEndEpilogue(Loc);
  return false;
}

MCAsmParserExtension *llvm::createCOFFMasmParser() {
  return new COFFMasmParser;
}
