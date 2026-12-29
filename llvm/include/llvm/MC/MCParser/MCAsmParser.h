//===- llvm/MC/MCAsmParser.h - Abstract Asm Parser Interface ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCPARSER_MCASMPARSER_H
#define LLVM_MC_MCPARSER_MCASMPARSER_H

#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/MC/MCAsmMacro.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/SMLoc.h"
#include <cstdint>
#include <string>
#include <utility>

namespace llvm {

class MCAsmInfo;
class MCAsmParserExtension;
class MCExpr;
class MCInstPrinter;
class MCInstrInfo;
class MCSection;
class MCStreamer;
class MCTargetAsmParser;
class SMDiagnostic;
class SourceMgr;
class raw_ostream;

struct InlineAsmIdentifierInfo {
  enum IdKind {
    IK_Invalid,  // Initial state. Unexpected after a successful parsing.
    IK_Label,    // Function/Label reference.
    IK_EnumVal,  // Value of enumeration type.
    IK_Var       // Variable.
  };
  // Represents an Enum value
  struct EnumIdentifier {
    int64_t EnumVal;
  };
  // Represents a label/function reference
  struct LabelIdentifier {
    void *Decl;
  };
  // Represents a variable
  struct VariableIdentifier {
    void *Decl;
    bool IsGlobalLV;
    unsigned Length;
    unsigned Size;
    unsigned Type;
  };
  // An InlineAsm identifier can only be one of those
  union {
    EnumIdentifier Enum;
    LabelIdentifier Label;
    VariableIdentifier Var;
  };
  bool isKind(IdKind kind) const { return Kind == kind; }
  // Initializers
  void setEnum(int64_t enumVal) {
    assert(isKind(IK_Invalid) && "should be initialized only once");
    Kind = IK_EnumVal;
    Enum.EnumVal = enumVal;
  }
  void setLabel(void *decl) {
    assert(isKind(IK_Invalid) && "should be initialized only once");
    Kind = IK_Label;
    Label.Decl = decl;
  }
  void setVar(void *decl, bool isGlobalLV, unsigned size, unsigned type) {
    assert(isKind(IK_Invalid) && "should be initialized only once");
    Kind = IK_Var;
    Var.Decl = decl;
    Var.IsGlobalLV = isGlobalLV;
    Var.Size = size;
    Var.Type = type;
    Var.Length = size / type;
  }
  InlineAsmIdentifierInfo() = default;

private:
  // Discriminate using the current kind.
  IdKind Kind = IK_Invalid;
};

// Generic type information for an assembly object.
// All sizes measured in bytes.
/// What MasmParser writes to .debug$S and .debug$T. The strings must outlive
/// the parser.
struct MasmDebugInfoOptions {
  /// The hash of the source files (/ZH); the values are those of the checksum
  /// kind in CodeView.
  enum ChecksumKind : uint8_t { MD5 = 1, SHA256 = 3, SHA384 = 4, SHA512 = 5 };

  bool Lines = false;   ///< Line numbers (/Zd).
  bool Symbols = false; ///< Procedures, labels, data and types (/Zi).
  ChecksumKind Checksum = SHA256;
  StringRef ObjectName;
  StringRef Producer;
  StringRef WorkingDir; ///< This and the next two are for /Zi only.
  StringRef Executable;
  StringRef SourceName;
};

struct AsmTypeInfo {
  StringRef Name;
  unsigned Size = 0;
  unsigned ElementSize = 0;
  unsigned Length = 0;
  /// MASM: the number of elements of the first initializer, for LENGTH and
  /// SIZE. (LENGTHOF and SIZEOF count all.)
  unsigned FirstLength = 1;
};

struct AsmFieldInfo {
  AsmTypeInfo Type;
  unsigned Offset = 0;
};

/// Generic Sema callback for assembly parser.
class LLVM_ABI MCAsmParserSemaCallback {
public:
  virtual ~MCAsmParserSemaCallback();

  virtual void LookupInlineAsmIdentifier(StringRef &LineBuf,
                                         InlineAsmIdentifierInfo &Info,
                                         bool IsUnevaluatedContext) = 0;
  virtual StringRef LookupInlineAsmLabel(StringRef Identifier, SourceMgr &SM,
                                         SMLoc Location, bool Create) = 0;
  virtual bool LookupInlineAsmField(StringRef Base, StringRef Member,
                                    unsigned &Offset) = 0;
};

/// Generic assembler parser interface, for use by target specific
/// assembly parsers.
class LLVM_ABI MCAsmParser {
public:
  using DirectiveHandler = bool (*)(MCAsmParserExtension*, StringRef, SMLoc);
  using ExtensionDirectiveHandler =
      std::pair<MCAsmParserExtension*, DirectiveHandler>;

  struct MCPendingError {
    SMLoc Loc;
    SmallString<64> Msg;
    SMRange Range;
  };

private:
  MCTargetAsmParser *TargetParser = nullptr;

protected: // Can only create subclasses.
  MCAsmParser(MCContext &, MCStreamer &, SourceMgr &, const MCAsmInfo &);

  MCContext &Ctx;
  MCStreamer &Out;
  SourceMgr &SrcMgr;
  const MCAsmInfo &MAI;
  AsmLexer Lexer;
  SmallVector<MCPendingError, 0> PendingErrors;

  /// Flag tracking whether any errors have been encountered.
  bool HadError = false;

  bool ShowParsedOperands = false;

  /// Flag tracking whether we're only interested in symbols, which allows us to
  /// avoid some work (e.g. resolving .incbin directives).
  // TODO: Adopt this in more places.
  bool SymbolScanningMode = false;

public:
  MCAsmParser(const MCAsmParser &) = delete;
  MCAsmParser &operator=(const MCAsmParser &) = delete;
  virtual ~MCAsmParser();

  virtual void addDirectiveHandler(StringRef Directive,
                                   ExtensionDirectiveHandler Handler) = 0;

  virtual void addAliasForDirective(StringRef Directive, StringRef Alias) = 0;

  MCContext &getContext() { return Ctx; }
  MCStreamer &getStreamer() { return Out; }
  SourceMgr &getSourceManager() { return SrcMgr; }
  AsmLexer &getLexer() { return Lexer; }
  const AsmLexer &getLexer() const { return Lexer; }

  MCTargetAsmParser &getTargetParser() const { return *TargetParser; }
  void setTargetParser(MCTargetAsmParser &P);

  virtual unsigned getAssemblerDialect() { return 0;}
  virtual void setAssemblerDialect(unsigned i) { }

  bool getShowParsedOperands() const { return ShowParsedOperands; }
  void setShowParsedOperands(bool Value) { ShowParsedOperands = Value; }

  void setSymbolScanningMode(bool Value) { SymbolScanningMode = Value; }

  /// Run the parser on the input source buffer.
  virtual bool Run(bool NoInitialTextSection, bool NoFinalize = false) = 0;

  virtual void setParsingMSInlineAsm(bool V) = 0;
  virtual bool isParsingMSInlineAsm() = 0;

  virtual bool discardLTOSymbol(StringRef) const { return false; }

  virtual bool isParsingMasm() const { return false; }

  virtual bool defineMacro(StringRef Name, StringRef Value) { return true; }

  /// Write MASM debug information; without line numbers and symbols only the
  /// names of the object and of the assembler, as ML64.EXE always does.
  virtual void enableMasmDebugInfo(const MasmDebugInfoOptions &Options) {}

  /// What the PROC directive says that is not the parser's own business.
  struct MasmProcInfo {
    StringRef Name; ///< As written; the symbol may have another one.
    MCSymbol *Sym = nullptr;
    bool Frame = false;   ///< FRAME: write unwind information.
    StringRef Handler;    ///< FRAME:handler, the exception handler.
    bool Private = false; ///< Not visible to other objects.
    bool Export = false;
  };
  /// Parse a MASM PROC directive from the name on.
  virtual bool parseMasmProc(MasmProcInfo &Info, SMLoc Loc) { return true; }
  /// Parse what follows .MODEL.
  virtual bool parseMasmModel() { return true; }
  /// Parse what follows the name of an OPTION. \p Found is false if the option
  /// is not one of those that concern procedures.
  virtual bool parseMasmOption(StringRef Option, bool &Found) {
    Found = false;
    return false;
  }
  /// The places of a MASM procedure: its first byte (the symbol is defined),
  /// the end of its prologue, and ENDP.
  virtual void noteMasmProcStart(MCSymbol *Proc, SMLoc Loc) {}
  /// A section that ML.EXE writes also when nothing is in it (_TEXT, _DATA).
  virtual void noteMasmImplicitSection(MCSection *Section) {}
  virtual void noteMasmProcPrologEnd() {}
  virtual void noteMasmProcEnd() {}
  /// The innermost open MASM procedure: none, one without FRAME, or one with
  /// FRAME (also the answer of a parser that is not MASM).
  enum MasmProcFrameState { MasmNoProc, MasmProcNoFrame, MasmProcFrame };
  /// A MASM STRUCT that is defined only further down.
  virtual bool isMasmLaterStruct(StringRef Name) const { return false; }
  virtual MasmProcFrameState getMasmProcFrameState() const {
    return MasmProcFrame;
  }
  /// ML64.EXE: an unwind directive outside a procedure is ignored (A4020),
  /// in a procedure without FRAME it is an error (A2221). Returns 0 to go
  /// on, 1 if the directive was ignored, 2 on an error; the statement is
  /// skipped in the last two.
  unsigned checkMasmUnwindContext(SMLoc Loc);

  virtual bool lookUpField(StringRef Name, AsmFieldInfo &Info) const {
    return true;
  }
  virtual bool lookUpField(StringRef Base, StringRef Member,
                           AsmFieldInfo &Info) const {
    return true;
  }

  virtual bool lookUpType(StringRef Name, AsmTypeInfo &Info) const {
    return true;
  }

  /// Look up a parameter or LOCAL of the open MASM procedure. \p Offset is
  /// relative to the frame pointer. \returns true if there is none.
  virtual bool lookUpMasmFrameVariable(StringRef Name, int64_t &Offset,
                                       AsmTypeInfo &Type) const {
    return true;
  }
  /// Parse a constant that comes from a MASM RECORD: the name of a field (its
  /// shift count), MASK or WIDTH of a field or record, or 'record <...>'.
  /// \p Found is false, and no token is consumed, if it is none of these.
  virtual bool parseMasmRecordExpr(int64_t &Value, bool &Found) {
    Found = false;
    return false;
  }
  /// The same for TYPE, SIZEOF, LENGTHOF, SIZE and LENGTH of a name.
  virtual bool parseMasmSizeOperator(int64_t &Value, bool &Found) {
    Found = false;
    return false;
  }

  /// ML64.EXE /Zp: the alignment of a STRUCT or UNION that does not give one.
  virtual void setMasmStructAlignment(unsigned Alignment) {}
  /// ML64.EXE /EP: the first pass writes the source to \p OS as it reads it,
  /// without what is only for the first pass: conditionals, macro definitions
  /// and loops are gone, macros and texts are expanded. ECHO is silent.
  virtual void setMasmPreprocessedOutput(raw_ostream *OS) {}

  /// MASM reads a source twice, so that code can refer to what is defined
  /// later. This parser only collects the definitions: it does not write
  /// messages of the source.
  virtual void startMasmFirstPass() {}
  /// Use what \p Parser, which has finished the first pass and must outlive
  /// this one, knows about the names that have no definition yet.
  virtual void setMasmFirstPass(const MCAsmParser &Parser) {}
  /// If the current token is the name of an EQU that the first pass found to be
  /// a text, replace it.
  virtual bool expandMasmForwardText() { return false; }
  /// Whether this is the name of an EXTERN of type ABS, an external constant.
  virtual bool isMasmExternalConstant(StringRef Name) const { return false; }
  /// 32-bit ASSUME: whether a segment register (ES, CS, SS, DS, FS, GS) is
  /// assumed to ERROR.
  virtual bool isMasmSegmentError(unsigned Index) const { return false; }
  /// Whether this is the type of a near label or a procedure: NEAR, PROC, or
  /// the name of a TYPEDEF.
  virtual bool isMasmCodeType(StringRef Name) const { return false; }

  /// Parse MS-style inline assembly.
  virtual bool parseMSInlineAsm(
      std::string &AsmString, unsigned &NumOutputs, unsigned &NumInputs,
      SmallVectorImpl<std::pair<void *, bool>> &OpDecls,
      SmallVectorImpl<std::string> &Constraints,
      SmallVectorImpl<std::string> &Clobbers, const MCInstrInfo *MII,
      MCInstPrinter *IP, MCAsmParserSemaCallback &SI) = 0;

  /// Emit a note at the location \p L, with the message \p Msg.
  virtual void Note(SMLoc L, const Twine &Msg, SMRange Range = {}) = 0;

  /// Emit a warning at the location \p L, with the message \p Msg.
  ///
  /// \return The return value is true, if warnings are fatal.
  virtual bool Warning(SMLoc L, const Twine &Msg, SMRange Range = {}) = 0;

  /// Return an error at the location \p L, with the message \p Msg. This
  /// may be modified before being emitted.
  ///
  /// \return The return value is always true, as an idiomatic convenience to
  /// clients.
  bool Error(SMLoc L, const Twine &Msg, SMRange Range = {});

  /// Emit an error at the location \p L, with the message \p Msg.
  ///
  /// \return The return value is always true, as an idiomatic convenience to
  /// clients.
  virtual bool printError(SMLoc L, const Twine &Msg, SMRange Range = {}) = 0;

  bool hasPendingError() { return !PendingErrors.empty(); }

  bool printPendingErrors() {
    bool rv = !PendingErrors.empty();
    for (auto &Err : PendingErrors) {
      printError(Err.Loc, Twine(Err.Msg), Err.Range);
    }
    PendingErrors.clear();
    return rv;
  }

  void clearPendingErrors() { PendingErrors.clear(); }

  bool addErrorSuffix(const Twine &Suffix);

  /// Get the next AsmToken in the stream, possibly handling file
  /// inclusion first.
  virtual const AsmToken &Lex() = 0;

  /// Get the current AsmToken from the stream.
  const AsmToken &getTok() const;

  /// Report an error at the current lexer location.
  bool TokError(const Twine &Msg, SMRange Range = {});

  bool parseTokenLoc(SMLoc &Loc);
  bool parseToken(AsmToken::TokenKind T, const Twine &Msg = "unexpected token");
  /// Attempt to parse and consume token, returning true on
  /// success.
  bool parseOptionalToken(AsmToken::TokenKind T);

  bool parseComma() { return parseToken(AsmToken::Comma, "expected comma"); }
  bool parseRParen() { return parseToken(AsmToken::RParen, "expected ')'"); }
  bool parseEOL();
  bool parseEOL(const Twine &ErrMsg);

  bool parseMany(function_ref<bool()> parseOne, bool hasComma = true);

  bool parseIntToken(int64_t &V, const Twine &ErrMsg = "expected integer");

  bool check(bool P, const Twine &Msg);
  bool check(bool P, SMLoc Loc, const Twine &Msg);

  /// Parse an identifier or string (as a quoted identifier) and set \p
  /// Res to the identifier contents.
  virtual bool parseIdentifier(StringRef &Res) = 0;

  /// Parse identifier and get or create symbol for it.
  bool parseSymbol(MCSymbol *&Res);

  /// Parse up to the end of statement and return the contents from the
  /// current token until the end of the statement; the current token on exit
  /// will be either the EndOfStatement or EOF.
  virtual StringRef parseStringToEndOfStatement() = 0;

  /// Parse the current token as a string which may include escaped
  /// characters and return the string contents.
  virtual bool parseEscapedString(std::string &Data) = 0;

  /// Parse an angle-bracket delimited string at the current position if one is
  /// present, returning the string contents.
  virtual bool parseAngleBracketString(std::string &Data) = 0;

  /// Skip to the end of the current statement, for error recovery.
  virtual void eatToEndOfStatement() = 0;

  /// Parse an arbitrary expression.
  ///
  /// \param Res - The value of the expression. The result is undefined
  /// on error.
  /// \return - False on success.
  virtual bool parseExpression(const MCExpr *&Res, SMLoc &EndLoc) = 0;
  bool parseExpression(const MCExpr *&Res);

  /// Parse a primary expression.
  ///
  /// \param Res - The value of the expression. The result is undefined
  /// on error.
  /// \return - False on success.
  virtual bool parsePrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc,
                                AsmTypeInfo *TypeInfo = nullptr) = 0;

  /// Parse an arbitrary expression, assuming that an initial '(' has
  /// already been consumed.
  ///
  /// \param Res - The value of the expression. The result is undefined
  /// on error.
  /// \return - False on success.
  virtual bool parseParenExpression(const MCExpr *&Res, SMLoc &EndLoc) = 0;

  /// Parse an expression which must evaluate to an absolute value.
  ///
  /// \param Res - The value of the absolute expression. The result is undefined
  /// on error.
  /// \return - False on success.
  virtual bool parseAbsoluteExpression(int64_t &Res) = 0;

  /// Ensure that we have a valid section set in the streamer. Otherwise,
  /// report an error and switch to .text.
  /// \return - False on success.
  virtual bool checkForValidSection() = 0;

  /// Parse a .gnu_attribute.
  bool parseGNUAttribute(SMLoc L, int64_t &Tag, int64_t &IntegerValue);

  bool parseAtSpecifier(const MCExpr *&Res, SMLoc &EndLoc);
  const MCExpr *applySpecifier(const MCExpr *E, uint32_t Variant);
};

/// Create an MCAsmParser instance for parsing assembly similar to gas syntax
LLVM_ABI MCAsmParser *createMCAsmParser(SourceMgr &, MCContext &, MCStreamer &,
                                        const MCAsmInfo &, unsigned CB = 0);

/// Create an MCAsmParser instance for parsing Microsoft MASM-style assembly
LLVM_ABI MCAsmParser *createMCMasmParser(SourceMgr &, MCContext &, MCStreamer &,
                                         const MCAsmInfo &, struct tm,
                                         unsigned CB = 0);

/// The message of an error as ML.EXE (ML64.EXE if \p Is64Bit) writes it, for
/// the error \p Diag reports.
LLVM_ABI std::string getMasmErrorMessage(const SMDiagnostic &Diag,
                                         bool Is64Bit);

} // end namespace llvm

#endif // LLVM_MC_MCPARSER_MCASMPARSER_H
