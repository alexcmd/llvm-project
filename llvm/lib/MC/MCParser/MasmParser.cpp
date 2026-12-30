//===- AsmParser.cpp - Parser for Assembly Files --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This class implements the parser for assembly files.
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/Regex.h"
#include "llvm/ADT/Twine.h"
#include "llvm/ADT/bit.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/DebugInfo/CodeView/CodeView.h"
#include "llvm/DebugInfo/CodeView/TypeIndex.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCCodeView.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDirectives.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInstPrinter.h"
#include "llvm/MC/MCInstrDesc.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCParser/AsmCond.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCAsmParserExtension.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCParser/MasmConstant.h"
#include "llvm/MC/MCSection.h"
#include "llvm/MC/MCSectionCOFF.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolCOFF.h"
#include "llvm/MC/MCTargetOptions.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/SMLoc.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cassert>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace llvm;

namespace {

/// Helper types for tracking macro definitions.
typedef std::vector<AsmToken> MCAsmMacroArgument;
typedef std::vector<MCAsmMacroArgument> MCAsmMacroArguments;

/// Helper class for storing information about an active macro instantiation.
struct MacroInstantiation {
  /// The location of the instantiation.
  SMLoc InstantiationLoc;

  /// The buffer where parsing should resume upon instantiation completion.
  unsigned ExitBuffer;

  /// The location where parsing should resume upon instantiation completion.
  SMLoc ExitLoc;

  /// The depth of TheCondStack at the start of the instantiation.
  size_t CondStackDepth;

  /// The line the instantiated statements have in the debug information: that
  /// of the macro's name, or of the ENDM of a REPEAT-like block.
  SMLoc DebugLoc;

  /// Whether this is a macro function.
  bool IsFunction = false;
};

struct ParseStatementInfo {
  /// The parsed operands from the last parsed statement.
  SmallVector<std::unique_ptr<MCParsedAsmOperand>, 8> ParsedOperands;

  /// The opcode from the last parsed instruction.
  unsigned Opcode = ~0U;

  /// Was there an error parsing the inline assembly?
  bool ParseError = false;

  /// The value associated with a macro exit.
  std::optional<std::string> ExitValue;

  SmallVectorImpl<AsmRewrite> *AsmRewrites = nullptr;

  ParseStatementInfo() = delete;
  ParseStatementInfo(SmallVectorImpl<AsmRewrite> *rewrites)
      : AsmRewrites(rewrites) {}
};

enum FieldType {
  FT_INTEGRAL, // Initializer: integer expression, stored as an MCExpr.
  FT_REAL,     // Initializer: real number, stored as an APInt.
  FT_STRUCT    // Initializer: struct initializer, stored recursively.
};

struct FieldInfo;
struct StructInfo {
  StringRef Name;
  bool IsUnion = false;
  bool Initializable = true;
  unsigned Alignment = 0;
  /// The largest alignment of the fields, and of those that are structures.
  unsigned AlignmentSize = 0;
  unsigned StructAlignmentSize = 0;
  /// The alignment is that of /Zp, not of the directive.
  bool HasDefaultAlignment = false;
  unsigned NextOffset = 0;
  unsigned Size = 0;
  std::vector<FieldInfo> Fields;
  StringMap<size_t> FieldsByName;

  FieldInfo &addField(StringRef FieldName, FieldType FT,
                      unsigned FieldAlignmentSize);

  StructInfo() = default;
  StructInfo(StringRef StructName, bool Union, unsigned AlignmentValue);
};

// FIXME: This should probably use a class hierarchy, raw pointers between the
// objects, and dynamic type resolution instead of a union. On the other hand,
// ownership then becomes much more complicated; the obvious thing would be to
// use BumpPtrAllocator, but the lack of a destructor makes that messy.

struct StructInitializer;
struct IntFieldInfo {
  SmallVector<const MCExpr *, 1> Values;

  IntFieldInfo() = default;
  IntFieldInfo(const SmallVector<const MCExpr *, 1> &V) { Values = V; }
  IntFieldInfo(SmallVector<const MCExpr *, 1> &&V) { Values = std::move(V); }
};
struct RealFieldInfo {
  SmallVector<APInt, 1> AsIntValues;
  /// A value of the STRUCT that is no real number: ML.EXE reports it where the
  /// field takes it.
  bool HasBadValue = false;

  RealFieldInfo() = default;
  RealFieldInfo(const SmallVector<APInt, 1> &V) { AsIntValues = V; }
  RealFieldInfo(SmallVector<APInt, 1> &&V) { AsIntValues = std::move(V); }
};
struct StructFieldInfo {
  std::vector<StructInitializer> Initializers;
  StructInfo Structure;

  StructFieldInfo() = default;
  StructFieldInfo(std::vector<StructInitializer> V, StructInfo S);
};

class FieldInitializer {
public:
  FieldType FT;
  union {
    IntFieldInfo IntInfo;
    RealFieldInfo RealInfo;
    StructFieldInfo StructInfo;
  };

  ~FieldInitializer();
  FieldInitializer(FieldType FT);

  FieldInitializer(SmallVector<const MCExpr *, 1> &&Values);
  FieldInitializer(SmallVector<APInt, 1> &&AsIntValues);
  FieldInitializer(std::vector<StructInitializer> &&Initializers,
                   struct StructInfo Structure);

  FieldInitializer(const FieldInitializer &Initializer);
  FieldInitializer(FieldInitializer &&Initializer);

  FieldInitializer &operator=(const FieldInitializer &Initializer);
  FieldInitializer &operator=(FieldInitializer &&Initializer);
};

struct StructInitializer {
  std::vector<FieldInitializer> FieldInitializers;
};

struct FieldInfo {
  // Offset of the field within the containing STRUCT.
  unsigned Offset = 0;

  // Total size of the field (= LengthOf * Type).
  unsigned SizeOf = 0;

  // Number of elements in the field (1 if scalar, >1 if an array).
  unsigned LengthOf = 0;

  // The number of elements of its first initializer, see AsmTypeInfo.
  unsigned FirstLength = 1;

  // Size of a single entry in this field, in bytes ("type" in MASM standards).
  unsigned Type = 0;

  FieldInitializer Contents;

  // For the debug information: the name, empty for a field without one, and the
  // type (see MasmParser::DebugTypes). A nested STRUCT ... ENDS has no type.
  StringRef Name;
  unsigned DebugType = 0;

  // The RECORD of an FT_INTEGRAL field that is one; its initializers are lists
  // of bit fields.
  StringRef RecordName;

  FieldInfo(FieldType FT) : Contents(FT) {}
};

StructFieldInfo::StructFieldInfo(std::vector<StructInitializer> V,
                                 StructInfo S) {
  Initializers = std::move(V);
  Structure = std::move(S);
}

StructInfo::StructInfo(StringRef StructName, bool Union,
                       unsigned AlignmentValue)
    : Name(StructName), IsUnion(Union), Alignment(AlignmentValue) {}

FieldInfo &StructInfo::addField(StringRef FieldName, FieldType FT,
                                unsigned FieldAlignmentSize) {
  if (!FieldName.empty())
    FieldsByName[FieldName.lower()] = Fields.size();
  Fields.emplace_back(FT);
  FieldInfo &Field = Fields.back();
  Field.Name = FieldName;
  // An empty STRUCT has no alignment.
  Field.Offset = llvm::alignTo(
      NextOffset, std::max(1U, std::min(Alignment, FieldAlignmentSize)));
  if (!IsUnion) {
    NextOffset = std::max(NextOffset, Field.Offset);
  }
  AlignmentSize = std::max(AlignmentSize, FieldAlignmentSize);
  if (FT == FT_STRUCT)
    StructAlignmentSize = std::max(StructAlignmentSize, FieldAlignmentSize);
  return Field;
}

/// A bit field of a RECORD, and a RECORD.
struct RecordField {
  StringRef Name;
  unsigned Width;
  unsigned Shift;
  uint64_t Default;
};
struct RecordInfo {
  StringRef Name;
  unsigned Width = 0; ///< In bits, of all fields.
  unsigned Size = 0;  ///< In bytes.
  std::vector<RecordField> Fields;
};

/// What LABEL, TYPEDEF, LOCAL, EXTERN and the parameters of PROC take.
struct QualifiedType {
  enum KindTy {
    QT_INTEGRAL,
    QT_REAL,
    QT_STRUCT,
    QT_RECORD,
    QT_POINTER,
    QT_CODE, ///< NEAR, FAR or PROC.
    QT_PROTO
  };
  KindTy Kind = QT_INTEGRAL;
  /// The directive of a simple type, or the name of the STRUCT or RECORD.
  StringRef Name;
  unsigned Size = 0;
  bool Far = false;
  unsigned DebugType = 0;
  unsigned Prototype = 0; ///< Index of that of a QT_PROTO.

  bool operator==(const QualifiedType &O) const {
    return Kind == O.Kind && Size == O.Size && Far == O.Far &&
           DebugType == O.DebugType && Prototype == O.Prototype &&
           Name.equals_insensitive(O.Name);
  }
};

/// The language type of .MODEL, OPTION LANGUAGE, PROC, PUBLIC and EXTERN
/// (32-bit only).
enum MasmLanguage {
  ML_NONE,
  ML_C,
  ML_SYSCALL,
  ML_STDCALL,
  ML_PASCAL,
  ML_FORTRAN,
  ML_BASIC
};

/// A parameter or LOCAL of a procedure.
struct FrameVariable {
  StringRef Name;
  QualifiedType Type;
  unsigned Length = 1;
  /// The count of a LOCAL as written: ML64.EXE lays out a negative one
  /// (n[-1]) backwards; the variable still has one element of its type.
  int64_t Count = 1;
  bool IsVarArg = false;
  int64_t Offset = 0; ///< From the frame pointer.
};

/// What PROTO says, or PROC about its parameters.
struct MasmPrototype {
  MasmLanguage Language = ML_NONE;
  bool Far = false;
  std::vector<FrameVariable> Params; ///< Without names.

  bool operator==(const MasmPrototype &O) const {
    return Language == O.Language && Far == O.Far &&
           Params.size() == O.Params.size() &&
           llvm::equal(Params, O.Params,
                       [](const FrameVariable &A, const FrameVariable &B) {
                         return A.IsVarArg == B.IsVarArg && A.Type == B.Type;
                       });
  }
  /// The size of the arguments on the stack.
  unsigned getParamBytes(unsigned Slot) const {
    unsigned Bytes = 0;
    for (const FrameVariable &V : Params)
      Bytes += alignTo(V.Type.Size, Slot);
    return Bytes;
  }
};

struct MasmProcedure {
  StringRef Name;
  size_t Index = 0; ///< The number of procedures before it.
  MasmLanguage Language = ML_NONE;
  bool Far = false;
  bool UnwindFrame = false; ///< PROC FRAME.
  bool ForceFrame = false;
  SmallVector<std::string, 4> UsedRegs;
  /// The parameters, then the LOCALs.
  std::vector<FrameVariable> Variables;
  unsigned NumParams = 0;
  StringMap<size_t> VariablesByName;
  unsigned ParamBytes = 0;
  int64_t LocalBytes = 0; ///< Below zero after negative counts.
  /// Nothing that ends the prologue has been seen yet.
  bool InPrologue = true;

  /// The code labels local to the procedure, with what their names stood for
  /// outside of it, and the symbols it refers to that had no definition then.
  SmallVector<std::pair<MCSymbol *, MCSymbol *>, 4> Labels;
  SmallPtrSet<MCSymbol *, 8> ForwardRefs;

  bool hasFrame() const { return ForceFrame || !Variables.empty(); }
  bool isCalleeCleanup() const {
    return Language == ML_STDCALL || Language == ML_PASCAL ||
           Language == ML_FORTRAN || Language == ML_BASIC;
  }
};

FieldInitializer::~FieldInitializer() {
  switch (FT) {
  case FT_INTEGRAL:
    IntInfo.~IntFieldInfo();
    break;
  case FT_REAL:
    RealInfo.~RealFieldInfo();
    break;
  case FT_STRUCT:
    StructInfo.~StructFieldInfo();
    break;
  }
}

FieldInitializer::FieldInitializer(FieldType FT) : FT(FT) {
  switch (FT) {
  case FT_INTEGRAL:
    new (&IntInfo) IntFieldInfo();
    break;
  case FT_REAL:
    new (&RealInfo) RealFieldInfo();
    break;
  case FT_STRUCT:
    new (&StructInfo) StructFieldInfo();
    break;
  }
}

FieldInitializer::FieldInitializer(SmallVector<const MCExpr *, 1> &&Values)
    : FT(FT_INTEGRAL) {
  new (&IntInfo) IntFieldInfo(std::move(Values));
}

FieldInitializer::FieldInitializer(SmallVector<APInt, 1> &&AsIntValues)
    : FT(FT_REAL) {
  new (&RealInfo) RealFieldInfo(std::move(AsIntValues));
}

FieldInitializer::FieldInitializer(
    std::vector<StructInitializer> &&Initializers, struct StructInfo Structure)
    : FT(FT_STRUCT) {
  new (&StructInfo) StructFieldInfo(std::move(Initializers), Structure);
}

FieldInitializer::FieldInitializer(const FieldInitializer &Initializer)
    : FT(Initializer.FT) {
  switch (FT) {
  case FT_INTEGRAL:
    new (&IntInfo) IntFieldInfo(Initializer.IntInfo);
    break;
  case FT_REAL:
    new (&RealInfo) RealFieldInfo(Initializer.RealInfo);
    break;
  case FT_STRUCT:
    new (&StructInfo) StructFieldInfo(Initializer.StructInfo);
    break;
  }
}

FieldInitializer::FieldInitializer(FieldInitializer &&Initializer)
    : FT(Initializer.FT) {
  switch (FT) {
  case FT_INTEGRAL:
    new (&IntInfo) IntFieldInfo(Initializer.IntInfo);
    break;
  case FT_REAL:
    new (&RealInfo) RealFieldInfo(Initializer.RealInfo);
    break;
  case FT_STRUCT:
    new (&StructInfo) StructFieldInfo(Initializer.StructInfo);
    break;
  }
}

FieldInitializer &
FieldInitializer::operator=(const FieldInitializer &Initializer) {
  if (FT != Initializer.FT) {
    switch (FT) {
    case FT_INTEGRAL:
      IntInfo.~IntFieldInfo();
      break;
    case FT_REAL:
      RealInfo.~RealFieldInfo();
      break;
    case FT_STRUCT:
      StructInfo.~StructFieldInfo();
      break;
    }
  }
  FT = Initializer.FT;
  switch (FT) {
  case FT_INTEGRAL:
    IntInfo = Initializer.IntInfo;
    break;
  case FT_REAL:
    RealInfo = Initializer.RealInfo;
    break;
  case FT_STRUCT:
    StructInfo = Initializer.StructInfo;
    break;
  }
  return *this;
}

FieldInitializer &FieldInitializer::operator=(FieldInitializer &&Initializer) {
  if (FT != Initializer.FT) {
    switch (FT) {
    case FT_INTEGRAL:
      IntInfo.~IntFieldInfo();
      break;
    case FT_REAL:
      RealInfo.~RealFieldInfo();
      break;
    case FT_STRUCT:
      StructInfo.~StructFieldInfo();
      break;
    }
  }
  FT = Initializer.FT;
  switch (FT) {
  case FT_INTEGRAL:
    IntInfo = Initializer.IntInfo;
    break;
  case FT_REAL:
    RealInfo = Initializer.RealInfo;
    break;
  case FT_STRUCT:
    StructInfo = Initializer.StructInfo;
    break;
  }
  return *this;
}

/// The concrete assembly parser instance.
// Note that this is a full MCAsmParser, not an MCAsmParserExtension!
// It's a peer of AsmParser, not of COFFAsmParser, WasmAsmParser, etc.
class MasmParser : public MCAsmParser {
private:
  SourceMgr::DiagHandlerTy SavedDiagHandler;
  void *SavedDiagContext;
  std::unique_ptr<MCAsmParserExtension> PlatformParser;

  /// This is the current buffer index we're lexing from as managed by the
  /// SourceMgr object.
  unsigned CurBuffer;

  /// time of assembly
  struct tm TM;

  BitVector EndStatementAtEOFStack;

  AsmCond TheCondState;
  std::vector<AsmCond> TheCondStack;

  /// maps directive names to handler methods in parser
  /// extensions. Extensions register themselves in this map by calling
  /// addDirectiveHandler.
  StringMap<ExtensionDirectiveHandler> ExtensionDirectiveMap;

  /// maps assembly-time variable names to variables.
  struct Variable {
    enum RedefinableKind { NOT_REDEFINABLE, WARN_ON_REDEFINITION, REDEFINABLE };

    StringRef Name;
    RedefinableKind Redefinable = REDEFINABLE;
    bool IsText = false;
    std::string TextValue;
  };
  StringMap<Variable> Variables;

  /// Stack of active struct definitions.
  SmallVector<StructInfo, 1> StructInProgress;

  /// Maps struct tags to struct definitions.
  StringMap<StructInfo> Structs;

  /// The RECORDs, the bit fields of all of them, and the TYPEDEFs.
  StringMap<RecordInfo> Records;
  StringMap<RecordField> RecordFields;
  StringMap<QualifiedType> Typedefs;

  std::vector<MasmPrototype> Prototypes;
  /// The prototypes of the symbols that PROTO, PROC or EXTERN has given one.
  DenseMap<const MCSymbol *, unsigned> SymbolPrototypes;

  /// The names of the 'name:' labels of each procedure, by
  /// MasmProcedure::Index.
  struct ProcLabelNames {
    StringRef Proc;
    SmallVector<StringRef, 4> Labels;
  };
  std::vector<ProcLabelNames> ProcLabels;

  /// MASM reads a source twice. The first pass collects definitions; the second
  /// one uses them for names it has no definition of yet.
  bool IsFirstPass = false;
  const MasmParser *FirstPass = nullptr;
  /// Definitions and IFDEF do not see what comes later.
  mutable bool IgnoreFirstPass = false;
  /// Parsing the initializer of DB, DW, ...: a register is an error there.
  bool InDataInitializer = false;
  /// The data directive (or the type of the TYPEDEF) of the data being
  /// parsed, whether it came through a TYPEDEF, and whether the data has no
  /// name.
  StringRef DataDirective;
  bool DataByTypedef = false;
  bool DataUnnamed = false;
  /// ML64.EXE: unnamed data of a type (BYTE, QWORD, ...) repeats a value once
  /// for a negative DUP count (named, it runs out of memory, A1004).
  bool negativeDupIsOnce() const {
    return DataUnnamed && !DataByTypedef && !DataDirective.empty() &&
           !StringSwitch<bool>(DataDirective.lower())
                .Cases({"db", "dw", "dd", "df", "dq", "dt"}, true)
                .Default(false);
  }
  bool isVectorDirective() const {
    // (ML64.EXE stores a number in an XMMWORD of a TYPEDEF.)
    return StringSwitch<bool>(DataDirective.lower())
        .Case("xmmword", !DataByTypedef)
        .Cases({"ymmword", "zmmword"}, true)
        .Default(false);
  }
  /// Forward references to texts that the current statement has expanded.
  unsigned NumForwardTexts = 0;

  /// The open procedures, innermost last, and one whose PROC directive is
  /// being parsed.
  std::vector<MasmProcedure> OpenProcs;
  MasmProcedure NextProc;
  /// Names of code labels that were local to a procedure, and where.
  StringMap<SMLoc> LocalLabels;
  /// The names of LABELs whose type was wrong (ML.EXE defines them).
  StringSet<> FailedLabels;
  struct SymbolRef {
    SMLoc Loc;
    unsigned Instruction; ///< Its number, 0 outside of instructions.
    unsigned Order;       ///< Among all references.
  };
  /// The references to each name and where they are: ML.EXE has no implicit
  /// external, a name never defined is an error on each line that uses it.
  MapVector<MCSymbol *, std::pair<std::string, SmallVector<SymbolRef, 1>>>
      SymbolRefs;
  unsigned NumSymbolRefs = 0;
  /// The number of the instruction being parsed (0: none), and the names it
  /// refers to that have no definition yet.
  unsigned NumInstructions = 0;
  unsigned CurrentInstruction = 0;
  SmallVector<std::pair<MCSymbol *, std::string>, 2> InstructionRefs;
  /// Errors that ML.EXE does not report if one of the symbols is never defined
  /// or, without symbols, if a fatal error follows. Decided at the end.
  struct HeldError {
    SMLoc Loc;
    std::string Text;
    SMRange Range;
    SmallVector<MCSymbol *, 2> Symbols;
  };
  std::vector<HeldError> HeldErrors;
  bool PrintsHeldErrors = false;
  /// The current statement is an instruction or data: ML.EXE evaluates its
  /// operands in the second pass, which a fatal error in the first prevents.
  bool IsSecondPassStatement = false;
  bool StructFieldValues = false;
  bool InMacroHeader = false;
  unsigned StructFieldDupDepth = 0;
  void holdError(SMLoc Loc, StringRef Text, SMRange Range,
                 ArrayRef<MCSymbol *> Symbols);
  void holdOperandErrors();
  bool isNeverDefined(const MCSymbol *Sym) const;
  void noteReferenceAt(MCSymbol *Sym, StringRef Name, SMLoc Loc);
  /// Symbols that were referenced outside of any open procedure before they
  /// had a definition, and those of EXTERN.
  DenseSet<const MCSymbol *> OutsideRefs;
  DenseSet<const MCSymbol *> ExternSymbols;
  /// The names of EXTERN and EXTERNDEF with the type ABS, lower case.
  StringSet<> ExternConstants;
  /// Those of EXTERN (not EXTERNDEF), which cannot be defined here.
  DenseSet<const MCSymbol *> PlainExterns;
  /// The symbols of PUBLIC and EXTERNDEF: an equate can be one.
  DenseSet<const MCSymbol *> PublicSymbols;
  /// The symbols whose names a PROC directive has decorated, and their
  /// language types; those that PUBLIC gives a language type.
  DenseMap<const MCSymbol *, MasmLanguage> ProcSymbols;
  DenseMap<const MCSymbol *, MasmLanguage> PublicLanguages;
  DenseMap<const MCSymbol *, SMLoc> PublicLanguageLocs;

  /// .MODEL and OPTION LANGUAGE, OPTION PROC, PROLOGUE and EPILOGUE.
  MasmLanguage Language = ML_NONE;
  enum {
    VisibilityPublic,
    VisibilityPrivate,
    VisibilityExport
  } ProcVisibility = VisibilityPublic;
  bool GeneratePrologue = true;
  bool GenerateEpilogue = true;

  /// The initializers of OWORD and TBYTE with more than 64 bits.
  DenseMap<const MCExpr *, APInt> WideValues;

  /// Maps data location names to types.
  StringMap<AsmTypeInfo> KnownType;

  /// Stack of active macro instantiations.
  std::vector<MacroInstantiation*> ActiveMacros;

  /// List of bodies of anonymous macros.
  std::deque<MCAsmMacro> MacroLikeBodies;

  /// Keeps track of how many .macro's have been instantiated.
  unsigned NumOfMacroInstantiations;

  /// The values from the last parsed cpp hash file line comment if any.
  struct CppHashInfoTy {
    StringRef Filename;
    int64_t LineNumber;
    SMLoc Loc;
    unsigned Buf;
    CppHashInfoTy() : LineNumber(0), Buf(0) {}
  };
  CppHashInfoTy CppHashInfo;

  /// The filename from the first cpp hash file line comment, if any.
  StringRef FirstCppHashFilename;

  /// List of forward directional labels for diagnosis at the end.
  SmallVector<std::tuple<SMLoc, CppHashInfoTy, MCSymbol *>, 4> DirLabels;

  /// AssemblerDialect. ~OU means unset value and use value provided by MAI.
  /// Defaults to 1U, meaning Intel.
  unsigned AssemblerDialect = 1U;

  /// Are we parsing ms-style inline assembly?
  bool ParsingMSInlineAsm = false;

  /// CodeView debug information (/Zi, /Zd).
  struct DebugLineSection {
    MCSection *Section;
    MCSymbol *Begin;
    unsigned FuncId;
    unsigned File = 0;
    unsigned Line = 0;
  };
  /// The names are as in the source; the symbols can have others.
  struct DebugProc {
    MCSymbol *Sym;
    StringRef Name;
    MasmLanguage Language = ML_NONE;
    bool Far = false;
    MCSymbol *PrologEnd = nullptr;
    MCSymbol *End = nullptr;
    std::vector<FrameVariable> Variables;
    unsigned NumParams = 0;
    unsigned Type = 0;
    bool IsExtern = false; ///< Declared before as NEAR or PROC.
  };
  struct DebugData {
    MCSymbol *Sym;
    StringRef Name;
    unsigned Type;
  };
  struct DebugLabel {
    MCSymbol *Sym;
    StringRef Name;
    /// The index of the procedure it is local to, or -1.
    int Proc;
    bool Far = false;
  };
  /// A type that has a record of its own. The number of a type is that of the
  /// CodeView simple type, or FirstDebugType plus an index into DebugTypes.
  struct DebugType {
    enum { Named, Pointer, Label, Procedure } Kind;
    std::string Name;      ///< Named: a STRUCT or RECORD, lower case.
    StringRef Spelling;    ///< The name as it was first written.
    unsigned Referent = 0; ///< Of a Procedure: the index of its prototype.
    bool Far = false;
    unsigned Index = 0; ///< The type index once it is written.
    bool InProgress = false;
  };
  static constexpr unsigned FirstDebugType = 0x80000000;
  /// A user-defined type, in the order of the definitions.
  struct DebugUDT {
    StringRef Name;
    unsigned Type;
    bool IsTypedef;
  };
  std::optional<MasmDebugInfoOptions> DebugInfo;
  /// CodeView file number by source buffer, and by path: a file that is
  /// included twice is one file.
  DenseMap<unsigned, unsigned> DebugFileOfBuffer;
  StringMap<unsigned> DebugFiles;
  MapVector<MCSection *, DebugLineSection> DebugLineSections;
  std::vector<DebugProc> DebugProcs;
  std::vector<DebugData> DebugDatas;
  std::vector<DebugLabel> DebugLabels;
  std::vector<DebugType> DebugTypes;
  std::vector<DebugUDT> DebugUDTs;
  std::vector<unsigned> DebugExternTypes; ///< Of PROTO and EXTERN.
  std::vector<const MCSymbol *> ExternNearLabels;
  bool HasExternFar = false;
  /// EXTERN with a NEAR, FAR or PROC type.
  SmallPtrSet<const MCSymbol *, 8> ExternCodeSymbols;
  /// Names in upper case by their language (PASCAL, FORTRAN, BASIC).
  SmallPtrSet<const MCSymbol *, 8> UpperCaseSymbols;
  /// .SAFESEH (with /safeseh): the handler, the line, its name.
  struct SafeSEHHandler {
    MCSymbol *Sym;
    SMLoc Loc;
    std::string Name;
  };
  std::vector<SafeSEHHandler> SafeSEHHandlers;
  /// _TEXT and _DATA: ML.EXE (with .MODEL) and ML64.EXE write them always.
  std::vector<MCSection *> ImplicitSections;
  SmallVector<size_t, 1> OpenDebugProcs;

  /// X86MasmEncoding: the code labels since the last PROC.
  SmallVector<MCSymbol *, 8> LabelsBeforeProc;
  /// The contents of .debug$T, and the index of each record in it.
  SmallString<256> DebugTypeRecords;
  /// Pointers to a structure whose record is not written yet: its type number
  /// and where the pointer's referent is in DebugTypeRecords.
  SmallVector<std::pair<unsigned, size_t>, 2> PendingPointers;
  StringMap<unsigned> DebugTypeIndices;

  unsigned getDebugFile(unsigned Buffer);
  void emitDebugLine(SMLoc Loc);
  unsigned getNamedDebugType(StringRef Name);
  unsigned getPointerDebugType(unsigned Referent, bool Far);
  unsigned getLabelDebugType(bool Far);
  unsigned getDebugTypeNumber(const DebugType &Type);
  unsigned addDebugTypeRecord(codeview::TypeLeafKind Kind,
                              SmallVectorImpl<char> &Contents);
  unsigned addDebugClass(StringRef Name, uint32_t Size, unsigned Count,
                         SmallVectorImpl<char> &Fields);
  unsigned addDebugStruct(const StructInfo &Structure);
  unsigned addDebugRecord(const RecordInfo &Record);
  unsigned addDebugProcType(MasmLanguage Language, bool Far,
                            ArrayRef<FrameVariable> Params);
  unsigned getDebugTypeIndex(unsigned Type);
  bool isDebugTypeWritten(unsigned Type) const;
  void emitDebugInfo();

  /// '$' location-counter labels created (X86MasmEncoding).
  unsigned NumLocationLabels = 0;

  // Current <...> expression depth.
  unsigned AngleBracketDepth = 0U;

  // Number of locals defined.
  uint16_t LocalCounter = 0;

public:
  MasmParser(SourceMgr &SM, MCContext &Ctx, MCStreamer &Out,
             const MCAsmInfo &MAI, struct tm TM, unsigned CB = 0);
  MasmParser(const MasmParser &) = delete;
  MasmParser &operator=(const MasmParser &) = delete;
  ~MasmParser() override;

  bool Run(bool NoInitialTextSection, bool NoFinalize = false) override;

  void addDirectiveHandler(StringRef Directive,
                           ExtensionDirectiveHandler Handler) override {
    ExtensionDirectiveMap[Directive] = std::move(Handler);
    DirectiveKindMap.try_emplace(Directive, DK_HANDLER_DIRECTIVE);
  }

  void addAliasForDirective(StringRef Directive, StringRef Alias) override {
    DirectiveKindMap[Directive] = DirectiveKindMap[Alias];
  }

  /// @name MCAsmParser Interface
  /// {

  unsigned getAssemblerDialect() override {
    if (AssemblerDialect == ~0U)
      return MAI.getAssemblerDialect();
    else
      return AssemblerDialect;
  }
  void setAssemblerDialect(unsigned i) override {
    AssemblerDialect = i;
  }

  void Note(SMLoc L, const Twine &Msg, SMRange Range = {}) override;
  bool Warning(SMLoc L, const Twine &Msg, SMRange Range = {}) override;
  bool printError(SMLoc L, const Twine &Msg, SMRange Range = {}) override;

  enum ExpandKind { ExpandMacros, DoNotExpandMacros };
  const AsmToken &Lex(ExpandKind ExpandNextToken);
  const AsmToken &Lex() override { return Lex(ExpandMacros); }

  void setParsingMSInlineAsm(bool V) override {
    ParsingMSInlineAsm = V;
    // When parsing MS inline asm, we must lex 0b1101 and 0ABCH as binary and
    // hex integer literals.
    Lexer.setLexMasmIntegers(V);
  }
  bool isParsingMSInlineAsm() override { return ParsingMSInlineAsm; }

  bool isParsingMasm() const override { return true; }

  bool defineMacro(StringRef Name, StringRef Value) override;

  void enableMasmDebugInfo(const MasmDebugInfoOptions &Options) override;
  void noteMasmProcStart(MCSymbol *Proc, SMLoc Loc) override;
  bool isMasmLaterStruct(StringRef Name) const override {
    return !Structs.count(Name.lower()) && findStruct(Name);
  }
  MasmProcFrameState getMasmProcFrameState() const override {
    if (OpenProcs.empty())
      return MasmNoProc;
    return OpenProcs.back().UnwindFrame ? MasmProcFrame : MasmProcNoFrame;
  }
  void noteMasmProcPrologEnd() override;
  void noteMasmProcEnd() override;

  bool lookUpField(StringRef Name, AsmFieldInfo &Info) const override;
  bool lookUpField(StringRef Base, StringRef Member,
                   AsmFieldInfo &Info) const override;

  bool lookUpType(StringRef Name, AsmTypeInfo &Info) const override;
  bool lookUpMasmFrameVariable(StringRef Name, int64_t &Offset,
                               AsmTypeInfo &Type) const override;
  bool parseMasmRecordExpr(int64_t &Value, bool &Found) override;
  bool parseMasmSizeOperator(int64_t &Value, bool &Found) override;

  void startMasmFirstPass() override { IsFirstPass = true; }
  void setMasmFirstPass(const MCAsmParser &Parser) override {
    FirstPass = static_cast<const MasmParser *>(&Parser);
  }
  bool expandMasmForwardText() override;
  void setMasmStructAlignment(unsigned Alignment) override {
    DefaultStructAlignment = Alignment;
  }
  void setMasmPreprocessedOutput(raw_ostream *OS) override {
    PreprocessedOS = OS;
  }
  /// 32-bit ASSUME: the segment registers assumed to ERROR (ES, CS, SS, DS,
  /// FS, GS); .MODEL FLAT assumes FS and GS to ERROR.
  bool SegmentError[6] = {};
  bool SawProc = false; ///< A PROC directive, even a wrong one.
  bool CheckFrameNames = true; ///< Parameters against the names in use.
  bool SawFatalError = false; ///< An error at which ML.EXE stops (A1xxx).
  StringSet<> PrintedErrors; ///< Buffer, line and text of each error.
  bool ModelFlat = false;
  bool isMasmSegmentError(unsigned Index) const override {
    return Index < 6 && SegmentError[Index];
  }
  bool parseDirectiveAssume();
  bool parseDirectiveInvoke(SMLoc Loc);
  bool isMasmExternalConstant(StringRef Name) const override {
    return ExternConstants.contains(Name.lower());
  }
  bool isMasmCodeType(StringRef Name) const override;

  bool parseMasmProc(MasmProcInfo &Info, SMLoc Loc) override;
  bool parseMasmModel() override;
  bool parseMasmOption(StringRef Option, bool &Found) override;

  bool parseMSInlineAsm(std::string &AsmString, unsigned &NumOutputs,
                        unsigned &NumInputs,
                        SmallVectorImpl<std::pair<void *, bool>> &OpDecls,
                        SmallVectorImpl<std::string> &Constraints,
                        SmallVectorImpl<std::string> &Clobbers,
                        const MCInstrInfo *MII, MCInstPrinter *IP,
                        MCAsmParserSemaCallback &SI) override;

  bool parseExpression(const MCExpr *&Res);
  bool parseExpression(const MCExpr *&Res, SMLoc &EndLoc) override;
  /// The target's primary expression; not a register in data.
  bool parseTargetPrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc);
  bool parsePrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc,
                        AsmTypeInfo *TypeInfo) override;
  bool parseParenExpression(const MCExpr *&Res, SMLoc &EndLoc) override;
  bool parseAbsoluteExpression(int64_t &Res) override;

  /// Parse a floating point expression using the float \p Semantics
  /// and set \p Res to the value.
  bool parseRealValue(const fltSemantics &Semantics, APInt &Res);
  bool *BadRealDefault = nullptr; ///< In the REAL4... of a STRUCT.
  bool InRealField = false;       ///< In the value of such a field.

  /// \p Expr has a name that is never defined, which the end of the file
  /// reports.
  bool usesNeverDefined(const MCExpr *Expr) const;

  /// Parse an identifier or string (as a quoted identifier)
  /// and set \p Res to the identifier contents.
  enum IdentifierPositionKind { StandardPosition, StartOfStatement };
  bool parseIdentifier(StringRef &Res, IdentifierPositionKind Position);
  bool parseIdentifier(StringRef &Res) override {
    return parseIdentifier(Res, StandardPosition);
  }
  void eatToEndOfStatement() override;

  /// ML-SKIPPED-TEXT: the rest of the line from \p Pos, not lexed, as ML64.EXE reads a skipped line or ECHO text.
  StringRef getRestOfLine(const char *Pos) const;
  std::string takeRestOfLine(const char *Pos, const char **End = nullptr);
  void eatToEndOfLine();
  std::string takeMessage(const char *Pos);
  bool isConditionalDirective(StringRef Line) const;

  bool checkForValidSection() override;

  /// }

private:
  bool expandMacros();
  const AsmToken peekTok(bool ShouldSkipSpace = true);

  bool parseStatement(ParseStatementInfo &Info,
                      MCAsmParserSemaCallback *SI);
  bool parseCurlyBlockScope(SmallVectorImpl<AsmRewrite>& AsmStrRewrites);
  bool parseCppHashLineFilenameComment(SMLoc L);

  bool expandMacro(raw_svector_ostream &OS, StringRef Body,
                   ArrayRef<MCAsmMacroParameter> Parameters,
                   ArrayRef<MCAsmMacroArgument> A,
                   const std::vector<std::string> &Locals, SMLoc L);

  /// Are we inside a macro instantiation?
  bool isInsideMacroInstantiation() {return !ActiveMacros.empty();}

  /// Handle entry to macro instantiation.
  ///
  /// \param M The macro.
  /// \param NameLoc Instantiation location.
  bool handleMacroEntry(
      const MCAsmMacro *M, SMLoc NameLoc,
      AsmToken::TokenKind ArgumentEndTok = AsmToken::EndOfStatement);

  /// Handle invocation of macro function.
  ///
  /// \param M The macro.
  /// \param NameLoc Invocation location.
  bool handleMacroInvocation(const MCAsmMacro *M, SMLoc NameLoc);

  /// Handle exit from macro instantiation.
  void handleMacroExit();

  /// Extract AsmTokens for a macro argument.
  bool
  parseMacroArgument(std::string &Text,
                     AsmToken::TokenKind EndTok = AsmToken::EndOfStatement);

  /// Parse all macro arguments for a given macro.
  bool
  parseMacroArguments(const MCAsmMacro *M, MCAsmMacroArguments &A,
                      AsmToken::TokenKind EndTok = AsmToken::EndOfStatement);

  void printMacroInstantiations();

  bool expandStatement(SMLoc Loc);

  void printMessage(SMLoc Loc, SourceMgr::DiagKind Kind, const Twine &Msg,
                    SMRange Range = {}) const {
    ArrayRef<SMRange> Ranges(Range);
    SrcMgr.PrintMessage(Loc, Kind, Msg, Ranges);
  }
  static void DiagHandler(const SMDiagnostic &Diag, void *Context);

  bool lookUpField(const StructInfo &Structure, StringRef Member,
                   AsmFieldInfo &Info) const;

  /// The STRUCT of that name or TYPEDEF, or null.
  const StructInfo *findStruct(StringRef Name) const;

  bool is64Bit() const { return getContextTriple().isArch64Bit(); }
  const Triple &getContextTriple() const { return Ctx.getTargetTriple(); }

  /// Enter the specified file. This returns true on failure.
  bool enterIncludeFile(const std::string &Filename);

  /// Reset the current lexer position to that given by \p Loc. The
  /// current token is not set; clients should ensure Lex() is called
  /// subsequently.
  ///
  /// \param InBuffer If not 0, should be the known buffer id that contains the
  /// location.
  void jumpToLoc(SMLoc Loc, unsigned InBuffer = 0,
                 bool EndStatementAtEOF = true);

  /// Parse up to a token of kind \p EndTok and return the contents from the
  /// current token up to (but not including) this token; the current token on
  /// exit will be either this kind or EOF. Reads through instantiated macro
  /// functions and text macros.
  SmallVector<StringRef, 1> parseStringRefsTo(AsmToken::TokenKind EndTok);
  std::string parseStringTo(AsmToken::TokenKind EndTok);

  /// Parse up to the end of statement and return the contents from the current
  /// token until the end of the statement; the current token on exit will be
  /// either the EndOfStatement or EOF.
  StringRef parseStringToEndOfStatement() override;

  bool parseTextItem(std::string &Data);
  bool parseTextList(std::string &Data);
  bool setTextEquate(StringRef Name, SMLoc NameLoc, StringRef Value);
  bool setNumericEquate(StringRef Name, SMLoc NameLoc, const MCExpr *Expr,
                        bool IsRedefinable);
  bool cutText(std::string &Text, std::optional<int64_t> Start,
               std::optional<int64_t> Length, SMLoc Loc);
  std::string getNumberText(const MCExpr *Expr, int64_t Value);

  /// Whether \p Tok is a binary operator, and not the end of an initializer in
  /// angle brackets.
  bool isOperator(const AsmToken &Tok) const {
    return getMasmBinaryOperator(Tok) != MasmOperator::None &&
           !(AngleBracketDepth &&
             (Tok.is(AsmToken::Greater) || Tok.is(AsmToken::GreaterGreater)));
  }
  bool parsePrefixOperand(MasmOperator Op, const MCExpr *&Res, SMLoc &EndLoc);
  bool parseBinOpRHS(unsigned Precedence, const MCExpr *&Res, SMLoc &EndLoc);
  bool parseParenExpr(const MCExpr *&Res, SMLoc &EndLoc);

  // Generic (target and platform independent) directive parsing.
  enum DirectiveKind {
    DK_NO_DIRECTIVE, // Placeholder
    DK_HANDLER_DIRECTIVE,
    DK_ASSIGN,
    DK_EQU,
    DK_TEXTEQU,
    DK_SUBSTR,
    DK_SIZESTR,
    DK_INSTR,
    DK_ASCII,
    DK_ASCIZ,
    DK_STRING,
    DK_BYTE,
    DK_SBYTE,
    DK_WORD,
    DK_SWORD,
    DK_DWORD,
    DK_SDWORD,
    DK_FWORD,
    DK_QWORD,
    DK_SQWORD,
    DK_DB,
    DK_DD,
    DK_DF,
    DK_DQ,
    DK_DW,
    DK_REAL4,
    DK_REAL8,
    DK_REAL10,
    DK_ALIGN,
    DK_EVEN,
    DK_ORG,
    DK_ENDR,
    DK_EXTERN,
    DK_EXTERNDEF,
    DK_PUBLIC,
    DK_COMM,
    DK_SAFESEH,
    DK_COMMENT,
    DK_INCLUDE,
    DK_REPEAT,
    DK_WHILE,
    DK_FOR,
    DK_FORC,
    DK_IF,
    DK_IFE,
    DK_IFB,
    DK_IFNB,
    DK_IFDEF,
    DK_IFNDEF,
    DK_IFDIF,
    DK_IFDIFI,
    DK_IFIDN,
    DK_IFIDNI,
    DK_ELSEIF,
    DK_ELSEIFE,
    DK_ELSEIFB,
    DK_ELSEIFNB,
    DK_ELSEIFDEF,
    DK_ELSEIFNDEF,
    DK_ELSEIFDIF,
    DK_ELSEIFDIFI,
    DK_ELSEIFIDN,
    DK_ELSEIFIDNI,
    DK_ELSE,
    DK_ENDIF,

    DK_MACRO,
    DK_EXITM,
    DK_ENDM,
    DK_PURGE,
    DK_ERR,
    DK_ERRB,
    DK_ERRNB,
    DK_ERRDEF,
    DK_ERRNDEF,
    DK_ERRDIF,
    DK_ERRDIFI,
    DK_ERRIDN,
    DK_ERRIDNI,
    DK_ERRE,
    DK_ERRNZ,
    DK_ECHO,
    DK_LOCAL,
    DK_STRUCT,
    DK_UNION,
    DK_ENDS,
    DK_END,
    DK_PUSHFRAME,
    DK_PUSHREG,
    DK_PUSH2REGS,
    DK_SAVEREG,
    DK_SAVEXMM128,
    DK_SETFRAME,
    DK_RADIX,
  };

  /// Maps directive name --> DirectiveKind enum, for directives parsed by this
  /// class.
  StringMap<DirectiveKind> DirectiveKindMap;

  bool isMacroLikeDirective();

  // Generic (target and platform independent) directive parsing.
  enum BuiltinSymbol {
    BI_NO_SYMBOL, // Placeholder
    BI_DATE,
    BI_TIME,
    BI_VERSION,
    BI_FILECUR,
    BI_FILENAME,
    BI_LINE,
    BI_CURSEG,
    BI_CPU,
    BI_INTERFACE,
    BI_CODE,
    BI_DATA,
    BI_FARDATA,
    BI_WORDSIZE,
    BI_CODESIZE,
    BI_DATASIZE,
    BI_MODEL,
    BI_STACK,
    BI_UNWINDVERSION,
  };

  /// Maps builtin name --> BuiltinSymbol enum, for builtins handled by this
  /// class.
  StringMap<BuiltinSymbol> BuiltinSymbolMap;

  const MCExpr *evaluateBuiltinValue(BuiltinSymbol Symbol, SMLoc StartLoc);

  std::optional<std::string> evaluateBuiltinTextMacro(BuiltinSymbol Symbol,
                                                      SMLoc StartLoc);

  // Generic (target and platform independent) directive parsing.
  enum BuiltinFunction {
    BI_NO_FUNCTION, // Placeholder
    BI_CATSTR,
    BI_SUBSTR,
    BI_SIZESTR,
    BI_INSTR,
  };

  /// Maps builtin name --> BuiltinFunction enum, for builtins handled by this
  /// class.
  StringMap<BuiltinFunction> BuiltinFunctionMap;

  bool evaluateBuiltinMacroFunction(BuiltinFunction Function, StringRef Name,
                                    std::string &Res, SMLoc &EndLoc);
  bool parseFunctionNumber(std::optional<int64_t> &Value);
  unsigned FunctionDepth = 0;
  bool evaluateMacroFunction(const MCAsmMacro *M, SMLoc NameLoc,
                             std::string &ExitValue, SMLoc &EndLoc);
  bool isMacroFunction(StringRef Name);
  bool evaluateFunctionAt(const char *&Pos, size_t Length, std::string &Value);
  /// The '(' without ')' in the arguments of a macro function. A ',' ends an
  /// argument anyway, as in ML64.EXE: (a, b) is "(a" and "b)".
  unsigned ArgumentParenLevel = 0;

  // ".ascii", ".asciz", ".string"
  bool parseDirectiveAscii(StringRef IDVal, bool ZeroTerminated);

  // "byte", "word", ...
  bool isWideLiteral();
  bool parseWideLiteral(const MCExpr *&Res, APInt &Value, bool &Negative);
  bool emitIntValue(const MCExpr *Value, unsigned Size);
  bool parseScalarInitializer(unsigned Size,
                              SmallVectorImpl<const MCExpr *> &Values,
                              unsigned StringPadLength = 0,
                              unsigned *FirstLength = nullptr);
  bool parseDupCount(const MCExpr *Count, int64_t &Repetitions,
                     unsigned *FirstLength);
  bool parseScalarInstList(
      unsigned Size, SmallVectorImpl<const MCExpr *> &Values,
      const AsmToken::TokenKind EndToken = AsmToken::EndOfStatement,
      unsigned *FirstLength = nullptr);
  bool emitIntegralValues(unsigned Size, const RecordInfo *Record,
                          unsigned *Count = nullptr,
                          unsigned *FirstLength = nullptr);
  bool addIntegralField(StringRef Name, unsigned Size,
                        const RecordInfo *Record);
  bool parseDirectiveValue(StringRef IDVal, unsigned Size,
                           const RecordInfo *Record = nullptr);
  bool parseDirectiveNamedValue(StringRef TypeName, unsigned Size,
                                StringRef Name, SMLoc NameLoc,
                                unsigned DebugType = 0,
                                const RecordInfo *Record = nullptr);

  // "real4", "real8", "real10"
  bool emitRealValues(const fltSemantics &Semantics, unsigned *Count = nullptr,
                      unsigned *FirstLength = nullptr);
  bool addRealField(StringRef Name, const fltSemantics &Semantics, size_t Size);
  bool parseDirectiveRealValue(StringRef IDVal, const fltSemantics &Semantics,
                               size_t Size);
  bool parseRealInstList(
      const fltSemantics &Semantics, SmallVectorImpl<APInt> &Values,
      const AsmToken::TokenKind EndToken = AsmToken::EndOfStatement,
      unsigned *FirstLength = nullptr);
  bool parseDirectiveNamedRealValue(StringRef TypeName,
                                    const fltSemantics &Semantics,
                                    unsigned Size, StringRef Name,
                                    SMLoc NameLoc);

  bool parseOptionalAngleBracketOpen();
  bool parseAngleBracketClose(const Twine &Msg = "expected '>'");

  bool parseFieldInitializer(const FieldInfo &Field,
                             FieldInitializer &Initializer);
  bool parseFieldInitializer(const FieldInfo &Field,
                             const IntFieldInfo &Contents,
                             FieldInitializer &Initializer);
  bool parseFieldInitializer(const FieldInfo &Field,
                             const RealFieldInfo &Contents,
                             FieldInitializer &Initializer);
  bool parseFieldInitializer(const FieldInfo &Field,
                             const StructFieldInfo &Contents,
                             FieldInitializer &Initializer);

  // "label", "typedef", "record", and data of the types they define
  bool parseQualifiedType(QualifiedType &Type);
  bool parsePrototype(QualifiedType &Type);
  bool parseDirectiveProto(StringRef Name, SMLoc NameLoc);
  bool setPrototype(MCSymbol *Sym, MasmPrototype Prototype, StringRef Name,
                    SMLoc Loc);
  unsigned getPrototype(const MasmPrototype &Prototype);
  bool parseDirectiveLabel(StringRef Name, SMLoc NameLoc);
  bool parseDirectiveTypedef(StringRef Name, SMLoc NameLoc);
  bool parseDirectiveRecord(StringRef Name, SMLoc NameLoc);
  bool parseTypedData(const QualifiedType &Type, StringRef TypeName,
                      StringRef Name, SMLoc NameLoc);
  /// \p Base gives the fields without a value (those of the definition if
  /// there is none).
  /// \p InExpression: ML.EXE does not check the value of a literal there.
  bool parseRecordInitializer(const RecordInfo &Record, uint64_t &Value,
                              std::optional<uint64_t> Base = std::nullopt,
                              bool InExpression = false);
  /// After the value of a record field that ML64.EXE does not use: the values
  /// of the fields that follow are not used either.
  bool IgnoreRestOfStruct = false;
  bool badRecordInitializer(const RecordInfo &Record, SMLoc Loc, bool InDup);
  bool scalarFieldWithArrayValue(SMLoc Loc);
  /// The value of a field is 'count DUP (...)'.
  bool startsWithDup();
  bool parseRecordInstList(
      const RecordInfo &Record, SmallVectorImpl<const MCExpr *> &Values,
      const AsmToken::TokenKind EndToken = AsmToken::EndOfStatement,
      unsigned *FirstLength = nullptr);
  bool findDataType(StringRef Name, QualifiedType &Type) const;
  bool isNameTaken(StringRef Name) const;
  /// Report a name for a new symbol that is one of a TYPEDEF, a RECORD or its
  /// fields, or of a parameter or LOCAL of the open procedure.
  bool checkSymbolName(StringRef Name, SMLoc Loc);
  /// Is \p Name a register of the target in this mode?
  bool isRegisterName(StringRef Name);
  /// Report a register or a reserved word as the name of a new symbol.
  bool checkReservedName(StringRef Name, SMLoc Loc);
  /// Report a register where the name of a variable should be.
  bool checkNotRegister();

  // Procedures: "local", language types, generated code, label scopes
  bool parseDirectiveLocal();
  bool parseFrameVariable(MasmProcedure &Proc, bool IsLocal);
  std::optional<MasmLanguage> parseOptionalLanguage();
  void decorateName(MCSymbol *Sym, StringRef Name, MasmLanguage Lang,
                    std::optional<unsigned> ParamBytes = std::nullopt);
  bool emitGeneratedCode(ArrayRef<std::string> Lines, SMLoc Loc);
  bool emitPrologue(SMLoc Loc);
  bool parseReturn(StringRef Mnemonic, SMLoc Loc, bool &Done);
  MCSymbol *scopeLabel(MCSymbol *Sym, StringRef Name);
  void noteReference(MCSymbol *Sym);

  // What the first pass knows
  const AsmTypeInfo *findKnownType(StringRef Name) const;
  const MCExpr *findForwardConstant(StringRef Name) const;
  /// The first name that an expression took from a later constant; ML.EXE
  /// does not know it in IF and in the count of DUP.
  std::string ForwardConstantName;
  void expandText(StringRef Text, SMLoc Loc,
                  std::pair<SMLoc, SMLoc> Replaced = {});

  /// /Zp: the alignment of a STRUCT or UNION that does not give one.
  unsigned DefaultStructAlignment = 1;

  /// ML-EP: /EP, see setMasmPreprocessedOutput.
  raw_ostream *PreprocessedOS = nullptr;
  /// What has been replaced by a text, by its first character: its end, and
  /// the buffer of the text.
  DenseMap<const char *, std::pair<const char *, unsigned>> Replacements;
  /// The source line to write when the next statement starts, or null; its end
  /// if that is not the end of the line; and the line of the last statement.
  const char *PreprocessedLine = nullptr;
  const char *PreprocessedEnd = nullptr;
  const char *LastStatementLine = nullptr;
  bool writesPreprocessed() const { return PreprocessedOS && IsFirstPass; }
  std::pair<const char *, unsigned> findSourceLine(SMLoc Loc,
                                                   unsigned Buffer) const;
  const char *startPreprocessedStatement();
  void cutPreprocessedLine(SMLoc Loc);
  void writePreprocessedLine();
  void writePreprocessed(const char *Pos, const char *End, bool InMacro);
  const char *masmEpBodyStart(const AsmToken &StartToken) const;
  const char *masmEpBodyEnd(const AsmToken &EndToken,
                            StringRef Body) const;

  bool structFieldHasTooManyValues(unsigned LengthOf);
  bool parseStructInitializer(const StructInfo &Structure,
                              StructInitializer &Initializer);
  bool parseStructInstList(
      const StructInfo &Structure, std::vector<StructInitializer> &Initializers,
      const AsmToken::TokenKind EndToken = AsmToken::EndOfStatement,
      unsigned *FirstLength = nullptr);

  bool emitFieldValue(const FieldInfo &Field);
  bool emitFieldValue(const FieldInfo &Field, const IntFieldInfo &Contents);
  bool emitFieldValue(const FieldInfo &Field, const RealFieldInfo &Contents);
  bool emitFieldValue(const FieldInfo &Field, const StructFieldInfo &Contents);

  bool emitFieldInitializer(const FieldInfo &Field,
                            const FieldInitializer &Initializer);
  bool emitFieldInitializer(const FieldInfo &Field,
                            const IntFieldInfo &Contents,
                            const IntFieldInfo &Initializer);
  bool emitFieldInitializer(const FieldInfo &Field,
                            const RealFieldInfo &Contents,
                            const RealFieldInfo &Initializer);
  bool emitFieldInitializer(const FieldInfo &Field,
                            const StructFieldInfo &Contents,
                            const StructFieldInfo &Initializer);

  bool emitStructInitializer(const StructInfo &Structure,
                             const StructInitializer &Initializer);

  // User-defined types (structs, unions):
  bool emitStructValues(const StructInfo &Structure, unsigned *Count = nullptr,
                        unsigned *FirstLength = nullptr);
  bool addStructField(StringRef Name, const StructInfo &Structure);
  bool parseDirectiveStructValue(const StructInfo &Structure,
                                 StringRef Directive, SMLoc DirLoc);
  bool parseDirectiveNamedStructValue(const StructInfo &Structure,
                                      StringRef Directive, SMLoc DirLoc,
                                      StringRef Name);

  // "=", "equ", "textequ"
  bool parseDirectiveEquate(StringRef IDVal, StringRef Name,
                            DirectiveKind DirKind, SMLoc NameLoc);
  bool parseDirectiveTextFunction(StringRef IDVal, StringRef Name,
                                  DirectiveKind DirKind, SMLoc NameLoc);

  bool parseDirectiveOrg(); // "org"

  bool emitAlignTo(int64_t Alignment, SMLoc Loc);
  bool parseDirectiveAlign();  // "align"
  bool parseDirectiveEven();   // "even"

  // macro directives
  bool parseDirectivePurgeMacro(SMLoc DirectiveLoc);
  bool parseDirectiveExitMacro(SMLoc DirectiveLoc, StringRef Directive,
                               std::string &Value);
  bool parseDirectiveEndMacro(StringRef Directive);
  bool parseDirectiveMacro(StringRef Name, SMLoc NameLoc);

  bool parseDirectiveStruct(StringRef Directive, DirectiveKind DirKind,
                            StringRef Name, SMLoc NameLoc);
  bool parseDirectiveNestedStruct(StringRef Directive, DirectiveKind DirKind);
  bool parseDirectiveEnds(StringRef Name, SMLoc NameLoc);
  bool parseDirectiveNestedEnds();

  bool parseDirectiveExtern(bool IsDefinedHere = false);

  /// Parse a directive like ".globl" which accepts a single symbol (which
  /// should be a label or an external).
  bool parseDirectiveSymbolAttribute(MCSymbolAttr Attr);

  bool parseDirectiveComm(bool IsLocal); // ".comm" and ".lcomm"
  bool parseMasmComm();
  bool parseDirectiveSafeSEH(SMLoc DirectiveLoc);
  SMLoc getMasmPreviousStatementLoc(SMLoc Loc) const;
  bool opensAfterParameterError();
  /// The lines that have the warning of .SAFESEH without /safeseh.
  SmallPtrSet<const char *, 2> SafeSEHWarnings;
  void checkSafeSEH();
  void adoptDefinitionSpelling(StringRef Name);
  void noteMasmImplicitSection(MCSection *Section) override {
    ImplicitSections.push_back(Section);
  }

  bool parseDirectiveComment(SMLoc DirectiveLoc); // "comment"

  bool parseDirectiveInclude(); // "include"

  // "if" or "ife"
  bool parseDirectiveIf(SMLoc DirectiveLoc, DirectiveKind DirKind);
  // "ifb" or "ifnb", depending on ExpectBlank.
  bool parseDirectiveIfb(SMLoc DirectiveLoc, bool ExpectBlank);
  // "ifidn", "ifdif", "ifidni", or "ifdifi", depending on ExpectEqual and
  // CaseInsensitive.
  bool parseDirectiveIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                           bool CaseInsensitive);
  // "ifdef" or "ifndef", depending on expect_defined
  bool parseDirectiveIfdef(SMLoc DirectiveLoc, bool expect_defined);
  // "elseif" or "elseife"
  bool parseDirectiveElseIf(SMLoc DirectiveLoc, DirectiveKind DirKind);
  // "elseifb" or "elseifnb", depending on ExpectBlank.
  bool parseDirectiveElseIfb(SMLoc DirectiveLoc, bool ExpectBlank);
  // ".elseifdef" or ".elseifndef", depending on expect_defined
  bool parseDirectiveElseIfdef(SMLoc DirectiveLoc, bool expect_defined);
  // "elseifidn", "elseifdif", "elseifidni", or "elseifdifi", depending on
  // ExpectEqual and CaseInsensitive.
  bool parseDirectiveElseIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                               bool CaseInsensitive);
  bool parseDirectiveElse(SMLoc DirectiveLoc);   // "else"
  bool parseDirectiveEndIf(SMLoc DirectiveLoc);  // "endif"
  bool parseEscapedString(std::string &Data) override;
  bool parseAngleBracketString(std::string &Data) override;

  // Macro-like directives
  MCAsmMacro *parseMacroLikeBody(SMLoc DirectiveLoc);
  void instantiateMacroLikeBody(MCAsmMacro *M, SMLoc DirectiveLoc,
                                raw_svector_ostream &OS);
  void instantiateMacroLikeBody(MCAsmMacro *M, SMLoc DirectiveLoc,
                                SMLoc ExitLoc, raw_svector_ostream &OS);
  bool parseDirectiveRepeat(SMLoc DirectiveLoc, StringRef Directive);
  bool parseDirectiveFor(SMLoc DirectiveLoc, StringRef Directive);
  bool parseDirectiveForc(SMLoc DirectiveLoc, StringRef Directive);
  bool parseDirectiveWhile(SMLoc DirectiveLoc);

  // "_emit" or "__emit"
  bool parseDirectiveMSEmit(SMLoc DirectiveLoc, ParseStatementInfo &Info,
                            size_t Len);

  // "align"
  bool parseDirectiveMSAlign(SMLoc DirectiveLoc, ParseStatementInfo &Info);

  // "end"
  bool parseDirectiveEnd(SMLoc DirectiveLoc);

  // ".err"
  bool parseDirectiveError(SMLoc DirectiveLoc);
  // ".errb" or ".errnb", depending on ExpectBlank.
  bool parseDirectiveErrorIfb(SMLoc DirectiveLoc, bool ExpectBlank);
  // ".errdef" or ".errndef", depending on ExpectBlank.
  bool parseDirectiveErrorIfdef(SMLoc DirectiveLoc, bool ExpectDefined);
  // ".erridn", ".errdif", ".erridni", or ".errdifi", depending on ExpectEqual
  // and CaseInsensitive.
  bool parseDirectiveErrorIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                                bool CaseInsensitive);
  // ".erre" or ".errnz", depending on ExpectZero.
  bool parseDirectiveErrorIfe(SMLoc DirectiveLoc, bool ExpectZero);

  // ".radix"
  bool parseDirectiveRadix(SMLoc DirectiveLoc);

  // "echo"
  bool parseDirectiveEcho(SMLoc DirectiveLoc, const char *Text = nullptr);

  void initializeDirectiveKindMap();
  void initializeBuiltinSymbolMaps();
};

} // end anonymous namespace

namespace llvm {

extern cl::opt<unsigned> AsmMacroMaxNestingDepth;

} // end namespace llvm

enum { DEFAULT_ADDRSPACE = 0 };

MasmParser::MasmParser(SourceMgr &SM, MCContext &Ctx, MCStreamer &Out,
                       const MCAsmInfo &MAI, struct tm TM, unsigned CB)
    : MCAsmParser(Ctx, Out, SM, MAI), CurBuffer(CB ? CB : SM.getMainFileID()),
      TM(TM) {
  HadError = false;
  // Save the old handler.
  SavedDiagHandler = SrcMgr.getDiagHandler();
  SavedDiagContext = SrcMgr.getDiagContext();
  // Set our own handler which calls the saved handler.
  SrcMgr.setDiagHandler(DiagHandler, this);
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer());
  EndStatementAtEOFStack.push_back(true);

  // Initialize the platform / file format parser.
  switch (Ctx.getObjectFileType()) {
  case MCContext::IsCOFF:
    PlatformParser.reset(createCOFFMasmParser());
    break;
  default:
    report_fatal_error("llvm-ml currently supports only COFF output.");
    break;
  }

  // ML.EXE and ML64.EXE: OPTION CASEMAP:NOTPUBLIC unless the source says
  // otherwise.
  Ctx.setMasmCaseMap(MCContext::MasmCaseMap::NotPublic);

  initializeDirectiveKindMap();
  PlatformParser->Initialize(*this);
  initializeBuiltinSymbolMaps();

  NumOfMacroInstantiations = 0;
}

MasmParser::~MasmParser() {
  assert((HadError || ActiveMacros.empty()) &&
         "Unexpected active macro instantiation!");

  // Restore the saved diagnostics handler and context for use during
  // finalization.
  SrcMgr.setDiagHandler(SavedDiagHandler, SavedDiagContext);
}

void MasmParser::printMacroInstantiations() {
  // Print the active macro instantiation stack.
  for (std::vector<MacroInstantiation *>::const_reverse_iterator
           it = ActiveMacros.rbegin(),
           ie = ActiveMacros.rend();
       it != ie; ++it)
    printMessage((*it)->InstantiationLoc, SourceMgr::DK_Note,
                 "while in macro instantiation");
}

void MasmParser::Note(SMLoc L, const Twine &Msg, SMRange Range) {
  printPendingErrors();
  printMessage(L, SourceMgr::DK_Note, Msg, Range);
  printMacroInstantiations();
}

bool MasmParser::Warning(SMLoc L, const Twine &Msg, SMRange Range) {
  if (getTargetParser().getTargetOptions().MCNoWarn)
    return false;
  if (getTargetParser().getTargetOptions().MCFatalWarnings)
    return Error(L, Msg, Range);
  printMessage(L, SourceMgr::DK_Warning, Msg, Range);
  printMacroInstantiations();
  return false;
}

/// The number and the text of ML.EXE for an error message of the parser and
/// of the X86 assembler.
/// ML.EXE names a token in its message: the one at \p P ("integer" for a
/// number, "in directive" at the end of the statement).
static std::string getMasmTokenAt(const char *P) {
  if (!P)
    return "in directive";
  while (*P == ' ' || *P == '\t')
    ++P;
  if (!*P || *P == '\r' || *P == '\n' || *P == ';')
    return "in directive";
  if (isDigit(*P))
    return "integer";
  auto IsName = [](char C) {
    return isAlnum(C) || C == '_' || C == '@' || C == '$' || C == '?';
  };
  if (!IsName(*P))
    return std::string(1, *P);
  const char *E = P;
  while (IsName(*E))
    ++E;
  return std::string(P, E);
}

/// The first name of the statement that \p P is in.
static std::string getMasmFirstToken(const char *P, const char *Begin) {
  if (!P)
    return "";
  while (P > Begin && P[-1] != '\n')
    --P;
  return getMasmTokenAt(P);
}

/// The last line that is not empty, where ML.EXE reports what has no end.
static SMLoc getMasmLastLineLoc(const SourceMgr &SrcMgr) {
  const StringRef Text =
      SrcMgr.getMemoryBuffer(SrcMgr.getMainFileID())->getBuffer().rtrim();
  return SMLoc::getFromPointer(Text.empty() ? Text.data()
                                            : Text.data() + Text.size() - 1);
}

static bool isMasmShortDataDirective(StringRef Name) {
  return StringSwitch<bool>(Name.lower())
      .Cases({"db", "dw", "dd", "df", "dq", "dt"}, true)
      .Default(false);
}

static const char *const MasmDataDirectives[] = {
    "db", "dw", "dd", "df", "dq", "dt", "byte", "word", "dword", "fword",
    "qword", "tbyte", "sbyte", "sword", "sdword", "sqword", "real4", "real8",
    "real10"};

static std::string getMasmErrorText(const Twine &Msg, bool Is64Bit,
                                    const char *P = nullptr,
                                    const char *Begin = nullptr) {
  std::string Text = Msg.str();
  const bool InAlias = StringRef(Text).ends_with(" in alias directive");
  // Without the directive that the message names.
  static const Regex Suffix(
      " in ('[^']*' directive|[A-Za-z.=]+ directive|directive '[^']*')$");
  while (Suffix.match(Text))
    Text = Suffix.sub("", Text);
  if (Text.size() > 6 && Text[0] == 'A' && isDigit(Text[1]) && Text[5] == ':') {
    // (A suffix after ML.EXE's text, not its "syntax error : in directive".)
    if (StringRef(Text).ends_with(" in directive") &&
        !StringRef(Text).ends_with(": in directive"))
      Text.resize(Text.size() - strlen(" in directive"));
    return Text;
  }
  // (ML.EXE's "in directive" is the token at the end of a statement.)
  if (StringRef(Text).ends_with(" in directive"))
    Text.resize(Text.size() - strlen(" in directive"));
  const std::string Tok = getMasmTokenAt(P);
  // ML.EXE: an operand of no size; with another operand, no instruction.
  if (StringRef(Text).starts_with("ambiguous operand size for instruction")) {
    bool Comma = false;
    if (P && Begin) {
      const char *Q = P;
      while (Q > Begin && Q[-1] != '\n')
        --Q;
      for (; *Q && *Q != '\n' && *Q != ';'; ++Q)
        Comma |= *Q == ',';
    }
    return Comma ? "A2070:invalid instruction operands"
                 : "A2023:instruction operand must have size";
  }
  // ML.EXE: ALIAS takes two text items.
  if (Text == "expected <aliasName>" || Text == "expected <actualName>")
    return Tok == "<" ? "A2045:missing angle bracket or brace in literal"
                      : "A2051:text item required";
  if (InAlias && Text == "unexpected token")
    return "A2008:syntax error : " +
           (Tok == "," ? Tok : std::string("in directive"));
  // ML.EXE: a register of 64 bits is a name there.
  if (StringRef(Text).starts_with("register %") &&
      StringRef(Text).ends_with(" is only available in 64-bit mode"))
    return "A2006:undefined symbol : " + Tok;
  // ML.EXE: EXTERN name: without a type.
  if (Text == "expected type" && P && Begin) {
    const char *Q = P;
    while (Q > Begin && Q[-1] != ':' && Q[-1] != '\n')
      --Q;
    if (Q > Begin && Q[-1] == ':') {
      --Q;
      while (Q > Begin && (Q[-1] == ' ' || Q[-1] == '\t'))
        --Q;
      const char *E = Q;
      while (Q > Begin && (isAlnum(Q[-1]) || Q[-1] == '_' || Q[-1] == '@' ||
                           Q[-1] == '$' || Q[-1] == '?'))
        --Q;
      return "A2195:parameter or local cannot have void type : " +
             std::string(Q, E);
    }
  }
  // ML.EXE: CODE is no type of data.
  if (StringRef(Text).equals_insensitive("there is no data of type 'CODE'"))
    return "A2008:syntax error : " + getMasmFirstToken(P, Begin);
  // ML.EXE: a type that is not known is an undefined symbol; a data
  // directive as a type is a syntax error (ML64.EXE: a conflict of the name).
  if (Text == "unrecognized type") {
    if (llvm::is_contained(MasmDataDirectives, StringRef(Tok).lower()))
      return Is64Bit ? "A2004:symbol type conflict : " +
                           getMasmFirstToken(P, Begin)
                     : "A2008:syntax error : " + Tok;
    return "A2006:undefined symbol : " + Tok;
  }
  // ML.EXE: a syntax error, at the token where it stops.
  static const Regex SyntaxError(
      "^(expected newline|unexpected token|unexpected token in directive|"
      "unexpected token in PROC directive|expected the name of a parameter|"
      "expected ':' and the type of a parameter|"
      "expected ':' and the width of the field|USES is not allowed with FRAME|"
      "OPTION '.*' is currently unsupported|expected a register after USES|"
      "a language type must precede the visibility|expected identifier|"
      "expected name|expected a language type after OPTION LANGUAGE|"
      "\\.seh_\\* directives are not supported on this target)$");
  if (SyntaxError.match(Text))
    return "A2008:syntax error : " + Tok;
  if (Text == "unknown token in expression") {
    if (Tok == ".")
      return "A2081:missing operand after unary operator";
    if (Tok == "{" || Tok == "<")
      return "A2036:too many initial values for structure";
    return "A2008:syntax error : " + getMasmFirstToken(P, Begin);
  }
  static const std::pair<const char *, const char *> Table[] = {
      {"^Could not find include file '(.*)'$",
       "A1000:cannot open file : \\1"},
      {"^missing name in top-level '(.*)' directive$",
       "A2008:syntax error : \\1"},
      {"^expected a type$",
       "A2195:parameter or local cannot have void type"},
      {"^offset of a local variable is not a constant$",
       "A2098:invalid operand for OFFSET"},
      {"^Missing Frame in proc, no unwind code will be generated\\.$",
       "A2221:Missing Frame in proc, no unwind code will be generated."},
      {"^'.*' initializer initializes too many fields$",
       "A2036:too many initial values for structure"},
      {"^Expected struct initializer$",
       "A2179:structure improperly initialized"},
      {"^symbol '(.*)' is already defined$", "A2005:symbol redefinition : \\1"},
      {"^'(.*)' is already defined$", "A2005:symbol redefinition : \\1"},
      {"^'(.*)' is a register$", "A2008:syntax error : \\1"},
      {"^'(.*)' has no fields$", "A2159:structure cannot be instanced"},
      {"^BaseReg/IndexReg already set!$",
       "A2030:multiple index registers not allowed"},
      {"^Cannot initialize array field with scalar value$",
       "A2177:nested structure improperly initialized"},
      {"^LOCAL must follow PROC, before any code$",
       "A2012:PROC, MACRO, or macro repeat directive must precede LOCAL"},
      {"^VARARG must be the last parameter$",
       "A2129:VARARG parameter must be last parameter"},
      {"^VARARG needs the language type C$",
       "A2131:VARARG parameter requires C calling convention"},
      {"^a nested procedure, or one that contains another, cannot have "
       "parameters$",
       "A2144:cannot nest procedures"},
      {"^a procedure with parameters needs a language type$",
       "A2119:language type must be specified"},
      {"^a real number has 4, 8 or 10 bytes$",
       "A2176:floating-point initializer on an integer variable"},
      {"^cannot repeat value a negative number of times$",
       "A2092:count must be positive or zero"},
      {"^cannot subtract a symbol from a constant$",
       "A2094:operand must be relocatable"},
      {"^cannot use more than one symbol in memory operand$",
       "A2101:cannot add two relocatable labels"},
      {"^conflicting parameters or language type of '(.*)'$",
       "A2111:conflicting parameter definition"},
      {"^constant value does not fit in 32 bits$",
       "A2022:instruction operands must be the same size"},
      {"^division by zero$", "A2169:divide by zero in expression"},
      {"^expected '\\)' in expression$",
       "A2207:missing right parenthesis in expression"},
      {"^expected a field in '.*'$",
       "A2037:statement not allowed inside structure definition"},
      {"^expected absolute expression; not all symbols have known values$",
       "A2026:constant expected"},
      {"^expected an initializer for record '.*'$",
       "A2179:structure improperly initialized"},
      {"^expected section directive( before assembly directive)?$",
       "A2034:must be in segment block"},
      {"^expression has unknown type$", "A2143:expected data label"},
      {"^far procedures exist in 32-bit code only$",
       "A2008:syntax error : far"},
      {"^instruction requires: Not 64-bit mode$",
       "A2070:invalid instruction operands"},
      {"^invalid base\\+index expression$", "A2032:invalid use of register"},
      {"^invalid floating point literal$",
       "A2187:must use floating-point initializer"},
      {"^invalid instruction mnemonic '(.*)'$", "A2008:syntax error : \\1"},
      {"^invalid operand for instruction$",
       "A2022:instruction operands must be the same size"},
      {"^invalid register '(.*)' in USES$", "A2008:syntax error : \\1"},
      {"^invalid use of register '.*' in data$",
       "A2032:invalid use of register"},
      {"^literal value out of range.*$", "A2084:constant value too large"},
      {"^missing operand after unary operator.*$",
       "A2081:missing operand after unary operator"},
      {"^out of range literal value$",
       "A2071:initializer magnitude too large for specified size"},
      {"^redefinition of record '(.*)'$",
       "A2007:non-benign record redefinition : \\1"},
      {"^redefinition of type '(.*)'$", "A2004:symbol type conflict : \\1"},
      {"^register in a constant expression$", "A2026:constant expected"},
      {"^scale factor in address must be 1, 2, 4 or 8$",
       "A2083:invalid scale value"},
      {"^symbol in a constant expression$", "A2026:constant expected"},
      {"^the language type of '.*' differs from that of PROC$",
       "A2192:symbol language attribute conflict"},
      {"^there is no data of type '(.*)'$",
       "A2104:invalid type for a data declaration : \\1"},
      {"^too many values for record '.*'$", "A2138:invalid data initializer"},
      {"^unexpected register in expression$", "A2032:invalid use of register"},
      {"^unexpected token in argument list$",
       "A2206:missing operator in expression"},
      {"^unexpected token at start of statement$",
       "A2009:syntax error in expression"},
      {"^value of '(.*)' does not fit in [0-9]+ bits$",
       "A2071:initializer magnitude too large for specified size : \\1"},
      {"^Unable to lookup field reference!$",
       "A2166:structure field expected"},
      {"^unknown type '(.*)' of a field in '.*'$",
       "A2008:syntax error : \\1"},
      {"^unsupported relocation type$", "A2024:invalid operand size for "
                                        "instruction"},
      {"^expected ']' in expression$", "A2032:invalid use of register"},
      {"^expected '\\)'$", "A2009:syntax error in expression"},
  };
  for (const auto &[Pattern, Replacement] : Table) {
    const Regex RE(Pattern);
    if (RE.match(Text)) {
      std::string Result = RE.sub(Replacement, Text);
      // The name without the decoration of the C language.
      if (!Is64Bit && StringRef(Result).starts_with("A2005:symbol "
                                                     "redefinition : _"))
        Result.erase(Result.find(" : _") + 3, 1);
      return Result;
    }
  }
  return Msg.str();
}

/// The errors in the operand of an instruction or in the value of data that
/// ML.EXE finds in its second pass only.
static bool isMasmSecondPassError(StringRef Text) {
  return StringSwitch<bool>(Text.take_front(5))
      .Cases({"A2004", "A2006", "A2009", "A2016"}, true)
      .Cases({"A2026", "A2027", "A2029", "A2032"}, true)
      .Cases({"A2036", "A2050", "A2071", "A2076"}, true)
      .Cases({"A2083", "A2094", "A2098", "A2101"}, true)
      .Cases({"A2105", "A2108", "A2138", "A2167"}, true)
      .Cases({"A2169", "A2187", "A2206", "A2207"}, true)
      .Default(false);
}

void MasmParser::holdError(SMLoc Loc, StringRef Text, SMRange Range,
                           ArrayRef<MCSymbol *> Symbols) {
  HadError = true;
  // (In a macro, the line that calls it.)
  if (!ActiveMacros.empty()) {
    Loc = ActiveMacros.front()->InstantiationLoc;
    Range = SMRange();
  }
  HeldErrors.push_back({Loc, Text.str(), Range,
                        SmallVector<MCSymbol *, 2>(Symbols)});
}

/// No definition, EXTERN, PROTO or COMM of a symbol, at the end.
bool MasmParser::isNeverDefined(const MCSymbol *Sym) const {
  auto It = SymbolRefs.find(const_cast<MCSymbol *>(Sym));
  return Sym->isUndefined() && !Sym->isVariable() && !Sym->isCommon() &&
         !Sym->isTemporary() && !ExternSymbols.count(Sym) &&
         !SymbolPrototypes.count(Sym) &&
         !(It != SymbolRefs.end() && isMasmExternalConstant(It->second.first));
}

bool MasmParser::usesNeverDefined(const MCExpr *Expr) const {
  if (const auto *BE = dyn_cast<MCBinaryExpr>(Expr))
    return usesNeverDefined(BE->getLHS()) || usesNeverDefined(BE->getRHS());
  if (const auto *UE = dyn_cast<MCUnaryExpr>(Expr))
    return usesNeverDefined(UE->getSubExpr());
  const auto *Ref = dyn_cast<MCSymbolRefExpr>(Expr);
  if (!Ref || !FirstPass || !isNeverDefined(&Ref->getSymbol()))
    return false;
  const MCSymbol *Later =
      FirstPass->Ctx.lookupSymbol(Ref->getSymbol().getName());
  return !Later || FirstPass->isNeverDefined(Later);
}

/// ML.EXE: of an instruction with an undefined symbol only that is an error
/// (the first one), not what its operands are.
void MasmParser::holdOperandErrors() {
  if (!FirstPass || !CurrentInstruction)
    return;
  auto GetText = [&](const MCPendingError &E) {
    const char *Begin = nullptr;
    if (unsigned Buf = SrcMgr.FindBufferContainingLoc(E.Loc))
      Begin = SrcMgr.getMemoryBuffer(Buf)->getBufferStart();
    return getMasmErrorText(E.Msg, is64Bit(), E.Loc.getPointer(), Begin);
  };
  auto IsOperandError = [](StringRef Text) {
    return StringSwitch<bool>(Text.take_front(5))
        .Cases({"A2022", "A2023", "A2024", "A2032"}, true)
        .Cases({"A2070", "A2084", "A2101"}, true)
        .Cases({"A2016", "A2105", "A2143"}, true)
        .Cases({"A2000", "A2001", "A2076", "A2077", "A2152"}, true)
        .Default(false);
  };
  auto IsUndefined = [](StringRef Text) { return Text.starts_with("A2006:"); };

  SmallVector<std::string, 2> Texts;
  for (const MCPendingError &E : PendingErrors)
    Texts.push_back(GetText(E));
  SmallVector<MCSymbol *, 2> Symbols;
  const bool HasUndefined = any_of(Texts, IsUndefined);
  if (!HasUndefined) {
    for (const auto &[Sym, Name] : InstructionRefs) {
      const MCSymbol *Later = FirstPass->Ctx.lookupSymbol(Name);
      if (isNeverDefined(Sym) && (!Later || FirstPass->isNeverDefined(Later)))
        Symbols.push_back(Sym);
    }
    if (Symbols.empty())
      return;
  }

  SmallVector<MCPendingError, 0> Kept;
  bool SawUndefined = false;
  for (const auto &[E, Text] : zip_equal(PendingErrors, Texts)) {
    if (IsUndefined(Text)) {
      if (!SawUndefined)
        Kept.push_back(E);
      SawUndefined = true;
    } else if (!IsOperandError(Text)) {
      Kept.push_back(E);
    } else if (!HasUndefined) {
      // (If the symbol turns out to be defined, the error is reported.)
      holdError(E.Loc, Text, E.Range, Symbols);
    }
  }
  PendingErrors = std::move(Kept);
}

bool MasmParser::printError(SMLoc L, const Twine &Msg, SMRange Range) {
  HadError = true;
  const char *Begin = nullptr;
  if (unsigned Buf = SrcMgr.FindBufferContainingLoc(L))
    Begin = SrcMgr.getMemoryBuffer(Buf)->getBufferStart();
  const std::string Text =
      getMasmErrorText(Msg, is64Bit(), L.getPointer(), Begin);
  if (StringRef(Text).starts_with("A1"))
    SawFatalError = true;
  // ML.EXE: a fatal error in the first pass, so there is no second one.
  if (IsSecondPassStatement && !PrintsHeldErrors && FirstPass &&
      FirstPass->SawFatalError && isMasmSecondPassError(Text)) {
    holdError(L, Text, Range, {});
    return true;
  }
  // ML.EXE: an error in a macro (or a '%' line) is on the line that called
  // it; where in the expansion follows as a note.
  SMLoc Where = L;
  auto BufferName = [&](SMLoc Loc) {
    const unsigned Buf = SrcMgr.FindBufferContainingLoc(Loc);
    return Buf ? SrcMgr.getMemoryBuffer(Buf)->getBufferIdentifier()
               : StringRef();
  };
  while (BufferName(Where) == "<expansion>" &&
         SrcMgr.getParentIncludeLoc(SrcMgr.FindBufferContainingLoc(Where))
             .isValid())
    Where = SrcMgr.getParentIncludeLoc(SrcMgr.FindBufferContainingLoc(Where));
  if (!ActiveMacros.empty() && (BufferName(Where) == "<instantiation>" ||
                                BufferName(Where) == "<expansion>"))
    Where = ActiveMacros.front()->InstantiationLoc;
  // ML.EXE says a message once per line.
  if (const unsigned Buf = SrcMgr.FindBufferContainingLoc(Where))
    if (!PrintedErrors
             .insert((Twine(Buf) + ":" +
                      Twine(SrcMgr.getLineAndColumn(Where, Buf).first) + ":" +
                      Text)
                         .str())
             .second)
      return true;
  if (Where != L) {
    printMessage(Where, SourceMgr::DK_Error, Text);
    printMessage(L, SourceMgr::DK_Note, "in the expansion", Range);
    return true;
  }
  printMessage(L, SourceMgr::DK_Error, Text, Range);
  printMacroInstantiations();
  return true;
}

bool MasmParser::enterIncludeFile(const std::string &Filename) {
  std::string IncludedFile;
  unsigned NewBuf =
      SrcMgr.AddIncludeFile(Filename, Lexer.getLoc(), IncludedFile);
  if (!NewBuf)
    return true;

  CurBuffer = NewBuf;
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer());
  EndStatementAtEOFStack.push_back(true);
  return false;
}

void MasmParser::jumpToLoc(SMLoc Loc, unsigned InBuffer,
                           bool EndStatementAtEOF) {
  CurBuffer = InBuffer ? InBuffer : SrcMgr.FindBufferContainingLoc(Loc);
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer(),
                  Loc.getPointer(), EndStatementAtEOF);
}

bool MasmParser::expandMacros() {
  const AsmToken &Tok = getTok();
  const std::string IDLower = Tok.getIdentifier().lower();

  const llvm::MCAsmMacro *M = getContext().lookupMacro(IDLower);
  if (M && M->IsFunction && peekTok().is(AsmToken::LParen)) {
    // This is a macro function invocation; expand it in place.
    const SMLoc MacroLoc = Tok.getLoc();
    const StringRef MacroId = Tok.getIdentifier();
    Lexer.Lex();
    if (handleMacroInvocation(M, MacroLoc)) {
      Lexer.UnLex(AsmToken(AsmToken::Error, MacroId));
      Lexer.Lex();
    }
    return false;
  }

  std::optional<std::string> ExpandedValue;

  if (auto BuiltinIt = BuiltinSymbolMap.find(IDLower);
      BuiltinIt != BuiltinSymbolMap.end()) {
    ExpandedValue =
        evaluateBuiltinTextMacro(BuiltinIt->getValue(), Tok.getLoc());
  } else if (auto BuiltinFuncIt = BuiltinFunctionMap.find(IDLower);
             BuiltinFuncIt != BuiltinFunctionMap.end() &&
             peekTok().is(AsmToken::LParen)) {
    const StringRef Name = Tok.getIdentifier();
    const SMLoc NameLoc = Tok.getLoc();
    Lexer.Lex();
    std::string Res;
    SMLoc EndLoc;
    if (evaluateBuiltinMacroFunction(BuiltinFuncIt->getValue(), Name, Res,
                                     EndLoc))
      return true;
    expandText(Res, EndLoc, {NameLoc, EndLoc});
    return false;
  } else if (auto VarIt = Variables.find(IDLower);
             VarIt != Variables.end() && VarIt->getValue().IsText) {
    ExpandedValue = VarIt->getValue().TextValue;
  }

  if (!ExpandedValue)
    return true;
  // (ML64.EXE: @Line is a number, not a text.)
  expandText(*ExpandedValue, Tok.getEndLoc(),
             IDLower == "@line"
                 ? std::pair<SMLoc, SMLoc>()
                 : std::pair(Tok.getLoc(), Tok.getEndLoc()));
  return false;
}

/// ML-EP: /EP writes a macro body from its first line, not the end of the LOCAL line.
const char *MasmParser::masmEpBodyStart(const AsmToken &StartToken) const {
  const char *P = StartToken.getLoc().getPointer();
  if (!writesPreprocessed())
    return P;
  if (StartToken.is(AsmToken::EndOfStatement))
    P += StartToken.getString().size();
  const char *const Begin = SrcMgr.getMemoryBuffer(
                               SrcMgr.FindBufferContainingLoc(
                                   StartToken.getLoc()))
                               ->getBufferStart();
  while (P > Begin && P[-1] != '\n')
    --P;
  return P;
}

/// ML-EP: /EP writes each turn of a loop with its own indentation (no ENDM blanks).
const char *MasmParser::masmEpBodyEnd(const AsmToken &EndToken,
                                      StringRef Body) const {
  const char *const End = EndToken.getLoc().getPointer();
  if (!writesPreprocessed())
    return End;
  const char *P = End;
  while (P > Body.begin() && (P[-1] == ' ' || P[-1] == '\t' || P[-1] == '\r'))
    --P;
  return P > Body.begin() && P[-1] == '\n' ? P : End;
}

/// Go on with the first token of \p Text, and then at \p Loc. \p Replaced is
/// what /EP does not write but the text.
void MasmParser::expandText(StringRef Text, SMLoc Loc,
                            std::pair<SMLoc, SMLoc> Replaced) {
  std::unique_ptr<MemoryBuffer> Instantiation =
      MemoryBuffer::getMemBufferCopy(Text, "<instantiation>");

  // Jump to the macro instantiation and prime the lexer.
  CurBuffer = SrcMgr.AddNewSourceBuffer(std::move(Instantiation), Loc);
  if (writesPreprocessed() && Replaced.first.isValid())
    Replacements[Replaced.first.getPointer()] = {Replaced.second.getPointer(),
                                                 CurBuffer};
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer(), nullptr,
                  /*EndStatementAtEOF=*/false);
  EndStatementAtEOFStack.push_back(false);
  Lexer.Lex();
}

/// The source line of \p Loc, a place in \p Buffer, and its buffer: of the file
/// or macro, not of a text in the line.
std::pair<const char *, unsigned>
MasmParser::findSourceLine(SMLoc Loc, unsigned Buffer) const {
  // (The body of a macro has no parent; an included file has another name.)
  while (SrcMgr.getParentIncludeLoc(Buffer).isValid() &&
         SrcMgr.getMemoryBuffer(Buffer)->getBufferIdentifier().starts_with(
             "<")) {
    Loc = SrcMgr.getParentIncludeLoc(Buffer);
    Buffer = SrcMgr.FindBufferContainingLoc(Loc);
  }
  const char *Begin = SrcMgr.getMemoryBuffer(Buffer)->getBufferStart();
  const char *Pos = Loc.getPointer();
  while (Pos != Begin && Pos[-1] != '\n')
    --Pos;
  return {Pos, Buffer};
}

/// Write the line of the statement before this one. \returns the line of this
/// one, null if it is empty or a comment: that is written at once.
const char *MasmParser::startPreprocessedStatement() {
  const SMLoc Loc = getTok().getLoc();
  const auto [Line, Buffer] = findSourceLine(Loc, CurBuffer);
  // A statement after a label.
  if (PreprocessedLine && Line == LastStatementLine &&
      getTok().isNot(AsmToken::EndOfStatement))
    return Line;
  writePreprocessedLine();
  LastStatementLine = Line;
  if (getTok().isNot(AsmToken::EndOfStatement))
    return Line;
  // (This can also be the end of the statement before it.)
  if (!TheCondState.Ignore && Buffer == CurBuffer &&
      StringRef(Line, Loc.getPointer() - Line).trim(" \t").empty()) {
    PreprocessedLine = Line;
    writePreprocessedLine();
  }
  return nullptr;
}

/// The statement at \p Loc is not written, only the label before it.
void MasmParser::cutPreprocessedLine(SMLoc Loc) {
  if (!PreprocessedLine)
    return;
  const unsigned LocBuffer = SrcMgr.FindBufferContainingLoc(Loc);
  const auto [Line, Buffer] = findSourceLine(Loc, LocBuffer);
  if (Line != PreprocessedLine || Buffer != LocBuffer) {
    PreprocessedLine = nullptr;
    return;
  }
  const StringRef Label =
      StringRef(Line, Loc.getPointer() - Line).rtrim(" \t");
  PreprocessedLine = Label.empty() ? nullptr : Line;
  PreprocessedEnd = Label.end();
}

void MasmParser::writePreprocessedLine() {
  const char *Line = std::exchange(PreprocessedLine, nullptr);
  const char *End = std::exchange(PreprocessedEnd, nullptr);
  if (!Line)
    return;
  const MemoryBuffer &Buffer = *SrcMgr.getMemoryBuffer(
      SrcMgr.FindBufferContainingLoc(SMLoc::getFromPointer(Line)));
  if (!End) {
    // Up to the end of the line, or of the last one if it is continued.
    char Quote = 0;
    bool IsContinued = false, InComment = false;
    for (End = Line; End != Buffer.getBufferEnd(); ++End) {
      const char C = *End;
      if (C == '\n') {
        if (!IsContinued)
          break;
        IsContinued = InComment = false;
        Quote = 0;
      } else if (InComment || C == '\r' || C == ' ' || C == '\t') {
        continue;
      } else if (Quote) {
        if (C == Quote)
          Quote = 0;
      } else if (C == ';') {
        InComment = true;
      } else {
        IsContinued = C == '\\';
        if (C == '"' || C == '\'')
          Quote = C;
      }
    }
  }
  writePreprocessed(Line, End,
                    /*InMacro=*/Buffer.getBufferIdentifier() ==
                        "<instantiation>");
  *PreprocessedOS << "\r\n";
}

/// Write the source between \p Pos and \p End with its texts. The comments of
/// a macro (';;') are not written.
void MasmParser::writePreprocessed(const char *Pos, const char *End,
                                   bool InMacro) {
  char Quote = 0;
  while (Pos < End) {
    auto It = Replacements.find(Pos);
    if (It != Replacements.end()) {
      const auto [Next, Buffer] = It->second;
      const MemoryBuffer &Text = *SrcMgr.getMemoryBuffer(Buffer);
      writePreprocessed(Text.getBufferStart(), Text.getBufferEnd(),
                        /*InMacro=*/false);
      Pos = std::max(Next, Pos + 1);
      continue;
    }
    const char C = *Pos;
    if (InMacro && !Quote && C == ';' && Pos + 1 != End && Pos[1] == ';') {
      while (Pos != End && *Pos != '\n')
        ++Pos;
      continue;
    }
    if (C == '\n')
      *PreprocessedOS << "\r\n";
    else if (C != '\r')
      *PreprocessedOS << C;
    if (Quote ? C == Quote : C == '"' || C == '\'')
      Quote = Quote ? 0 : C;
    ++Pos;
  }
}

/// The type of the variable with this name, also of one that is defined later.
const AsmTypeInfo *MasmParser::findKnownType(StringRef Name) const {
  const std::string Key = Name.lower();
  auto It = KnownType.find(Key);
  if (It != KnownType.end())
    return &It->second;
  if (!FirstPass || IgnoreFirstPass)
    return nullptr;
  for (StringRef Symbol : {Name, StringRef(Key)})
    if (const MCSymbol *Sym = Ctx.lookupSymbol(Symbol))
      if (!Sym->isUndefined() || Sym->isVariable())
        return nullptr;
  It = FirstPass->KnownType.find(Key);
  return It == FirstPass->KnownType.end() ? nullptr : &It->second;
}

/// The value of an equate that is defined later: the last one of the first
/// pass.
const MCExpr *MasmParser::findForwardConstant(StringRef Name) const {
  if (!FirstPass)
    return nullptr;
  auto It = FirstPass->Variables.find(Name.lower());
  if (It == FirstPass->Variables.end() || It->second.IsText ||
      Variables.count(Name.lower()))
    return nullptr;
  const MCSymbol *Sym = FirstPass->Ctx.lookupSymbol(It->second.Name);
  if (!Sym || !Sym->isVariable())
    return nullptr;
  const auto *Value = dyn_cast<MCConstantExpr>(Sym->getVariableValue());
  return Value ? MasmConstant::get(*Value).createExpr(Ctx) : nullptr;
}

bool MasmParser::expandMasmForwardText() {
  // (In 'name.field' the second token is already there.)
  const AsmToken Tok = getTok();
  if (!FirstPass || Tok.isNot(AsmToken::Identifier) ||
      *Tok.getEndLoc().getPointer() == '.')
    return false;
  const std::string Key = Tok.getString().lower();
  auto It = FirstPass->Variables.find(Key);
  if (It == FirstPass->Variables.end() || !It->second.IsText ||
      Variables.count(Key) || NumForwardTexts == 100)
    return false;
  if (const MCSymbol *Sym = Ctx.lookupSymbol(Tok.getString()))
    if (!Sym->isUndefined() || ExternSymbols.count(Sym))
      return false;
  ++NumForwardTexts;
  expandText(It->second.TextValue, Tok.getEndLoc());
  while (getTok().is(AsmToken::Identifier) && !expandMacros())
    ;
  if (getTok().is(AsmToken::Eof))
    Lex();
  return true;
}

const AsmToken &MasmParser::Lex(ExpandKind ExpandNextToken) {
  if (Lexer.getTok().is(AsmToken::Error))
    Error(Lexer.getErrLoc(), Lexer.getErr());
  bool StartOfStatement = false;

  // if it's a end of statement with a comment in it
  if (getTok().is(AsmToken::EndOfStatement)) {
    // if this is a line comment output it.
    if (!getTok().getString().empty() && getTok().getString().front() != '\n' &&
        getTok().getString().front() != '\r' && MAI.preserveAsmComments())
      Out.addExplicitComment(Twine(getTok().getString()));
    StartOfStatement = true;
  }

  // ML.EXE: the parameter of FOR, IRP or FORC keeps its name, that of a text macro too.
  const bool LoopParameter =
      ExpandNextToken == ExpandMacros && getTok().is(AsmToken::Identifier) &&
      StringSwitch<bool>(getTok().getString().lower())
          .Cases({"irp", "for", "forc"}, true)
          .Default(false);
  const AsmToken *tok = &Lexer.Lex();

  // Recognize and bypass line continuations.
  // (Before the expansion: the first name of a continued line is a text too.)
  while (tok->is(AsmToken::BackSlash) &&
         peekTok().is(AsmToken::EndOfStatement)) {
    // Eat both the backslash and the end of statement.
    Lexer.Lex();
    tok = &Lexer.Lex();
  }

  while (ExpandNextToken == ExpandMacros && tok->is(AsmToken::Identifier) &&
         !InMacroHeader && !LoopParameter) {
    if (StartOfStatement) {
      AsmToken NextTok;
      MutableArrayRef<AsmToken> Buf(NextTok);
      size_t ReadCount = Lexer.peekTokens(Buf);
      if (ReadCount && NextTok.is(AsmToken::Identifier) &&
          StringSwitch<bool>(NextTok.getString())
              .CasesLower({"equ", "textequ", "catstr"}, true)
              .CasesLower({"substr", "sizestr", "instr"}, true)
              .Default(false)) {
        // This looks like an EQU or TEXTEQU directive; don't expand the
        // identifier, allowing for redefinitions.
        break;
      }
    }
    if (expandMacros())
      break;
  }

  // Parse comments here to be deferred until end of next statement.
  while (tok->is(AsmToken::Comment)) {
    if (MAI.preserveAsmComments())
      Out.addExplicitComment(Twine(tok->getString()));
    tok = &Lexer.Lex();
  }

  if (tok->is(AsmToken::Eof)) {
    // If this is the end of an included file, pop the parent file off the
    // include stack.
    SMLoc ParentIncludeLoc = SrcMgr.getParentIncludeLoc(CurBuffer);
    if (ParentIncludeLoc != SMLoc()) {
      EndStatementAtEOFStack.pop_back();
      jumpToLoc(ParentIncludeLoc, 0, EndStatementAtEOFStack.back());
      return Lex();
    }
    EndStatementAtEOFStack.pop_back();
    assert(EndStatementAtEOFStack.empty());
  }

  return *tok;
}

const AsmToken MasmParser::peekTok(bool ShouldSkipSpace) {
  AsmToken Tok;

  MutableArrayRef<AsmToken> Buf(Tok);
  size_t ReadCount = Lexer.peekTokens(Buf, ShouldSkipSpace);

  if (ReadCount == 0) {
    // If this is the end of an included file, pop the parent file off the
    // include stack.
    SMLoc ParentIncludeLoc = SrcMgr.getParentIncludeLoc(CurBuffer);
    if (ParentIncludeLoc != SMLoc()) {
      EndStatementAtEOFStack.pop_back();
      jumpToLoc(ParentIncludeLoc, 0, EndStatementAtEOFStack.back());
      return peekTok(ShouldSkipSpace);
    }
    EndStatementAtEOFStack.pop_back();
    assert(EndStatementAtEOFStack.empty());
  }

  assert(ReadCount == 1);
  return Tok;
}

bool MasmParser::Run(bool NoInitialTextSection, bool NoFinalize) {
  // Create the initial section, if requested.
  if (!NoInitialTextSection)
    Out.initSections(getTargetParser().getSTI());

  // Prime the lexer.
  Lex();

  HadError = false;
  AsmCond StartingCondState = TheCondState;
  SmallVector<AsmRewrite, 4> AsmStrRewrites;

  // While we have input, parse each statement.
  while (Lexer.isNot(AsmToken::Eof) ||
         SrcMgr.getParentIncludeLoc(CurBuffer) != SMLoc()) {
    // Skip through the EOF at the end of an inclusion.
    if (Lexer.is(AsmToken::Eof))
      Lex();

    ParseStatementInfo Info(&AsmStrRewrites);
    IsSecondPassStatement = false;
    bool HasError = parseStatement(Info, nullptr);

    // If we have a Lexer Error we are on an Error Token. Load in Lexer Error
    // for printing ErrMsg via Lex() only if no (presumably better) parser error
    // exists.
    if (HasError && !hasPendingError() && Lexer.getTok().is(AsmToken::Error))
      Lex();

    // parseStatement returned true so may need to emit an error.
    printPendingErrors();

    // Skipping to the next line if needed.
    if (HasError && !getLexer().justConsumedEOL())
      eatToEndOfStatement();
    // (An initializer that failed leaves its brackets.)
    if (HasError)
      AngleBracketDepth = 0;
    // ML.EXE stops at a fatal error (A1xxx).
    if (SawFatalError)
      break;
  }

  printPendingErrors();
  if (writesPreprocessed())
    writePreprocessedLine();

  // All errors should have been emitted.
  assert(!hasPendingError() && "unexpected error from parseStatement");

  if (!SawFatalError && (TheCondState.TheCond != StartingCondState.TheCond ||
                         TheCondState.Ignore != StartingCondState.Ignore)) {
    const SMLoc LastLoc = getMasmLastLineLoc(SrcMgr);
    printError(LastLoc, "A2088:END directive required at end of file");
    printError(LastLoc, "A1010:unmatched block nesting : if-else");
  }

  // Check to see that all assembler local symbols were actually defined.
  // Targets that don't do subsections via symbols may not want this, though,
  // so conservatively exclude them. Only do this if we're finalizing, though,
  // as otherwise we won't necessarily have seen everything yet.
  if (!NoFinalize) {
    // Temporary symbols like the ones for directional jumps don't go in the
    // symbol table. They also need to be diagnosed in all (final) cases.
    for (std::tuple<SMLoc, CppHashInfoTy, MCSymbol *> &LocSym : DirLabels) {
      if (std::get<2>(LocSym)->isUndefined()) {
        // Reset the state of any "# line file" directives we've seen to the
        // context as it was at the diagnostic site.
        CppHashInfo = std::get<1>(LocSym);
        printError(std::get<0>(LocSym), "directional label undefined");
      }
    }
  }

  // ML.EXE: a name that is used but never defined (nor EXTERN, PROTO or
  // COMM), a label of another procedure included, is an undefined symbol on
  // each line that uses it.
  if (!IsFirstPass && !SawFatalError) {
    PrintsHeldErrors = true;
    for (const HeldError &E : HeldErrors)
      if (none_of(E.Symbols,
                  [&](const MCSymbol *Sym) { return isNeverDefined(Sym); }))
        printError(E.Loc, E.Text, E.Range);
    // (Of an instruction, the first undefined symbol only.)
    DenseMap<unsigned, unsigned> FirstOfInstruction;
    for (const auto &[Sym, Ref] : SymbolRefs)
      if (isNeverDefined(Sym))
        for (const SymbolRef &R : Ref.second)
          if (R.Instruction) {
            unsigned &First =
                FirstOfInstruction.try_emplace(R.Instruction, R.Order)
                    .first->second;
            First = std::min(First, R.Order);
          }
    std::vector<std::pair<SMLoc, StringRef>> Undefined;
    for (const auto &[Sym, Ref] : SymbolRefs) {
      if (!isNeverDefined(Sym))
        continue;
      for (const SymbolRef &R : Ref.second)
        if (!R.Instruction ||
            FirstOfInstruction.lookup(R.Instruction) == R.Order)
          Undefined.push_back({R.Loc, Ref.first});
    }
    // In the order of the lines, once per line and name.
    auto Key = [&](const std::pair<SMLoc, StringRef> &U) {
      return std::make_tuple(SrcMgr.FindBufferContainingLoc(U.first),
                             SrcMgr.getLineAndColumn(U.first).first,
                             U.second.lower());
    };
    llvm::stable_sort(Undefined, [&](const auto &A, const auto &B) {
      return Key(A) < Key(B);
    });
    for (size_t I = 0; I != Undefined.size(); ++I)
      if (I == 0 || Key(Undefined[I]) != Key(Undefined[I - 1]))
        printError(Undefined[I].first,
                   "A2006:undefined symbol : " + Undefined[I].second);
  }

  if (!IsFirstPass && !SawFatalError)
    checkSafeSEH();

  // Finalize the output stream if there are no errors and if the client wants
  // us to.
  if (!HadError && !NoFinalize) {
    // ML.EXE (with .MODEL) and ML64.EXE: _TEXT and _DATA also when empty.
    if (!Out.hasRawTextSupport())
      for (MCSection *Section : ImplicitSections)
        Out.switchSection(Section);
    if (!IsFirstPass)
      for (const SafeSEHHandler &H : SafeSEHHandlers)
        Out.emitCOFFSafeSEH(H.Sym);
    if (DebugInfo)
      emitDebugInfo();
    Out.finish(Lexer.getLoc());
  }

  return HadError || getContext().hadError();
}

void MasmParser::enableMasmDebugInfo(const MasmDebugInfoOptions &Options) {
  DebugInfo = Options;
}

/// SHA-384 (FIPS 180-4), or SHA-512: llvm/Support has neither.
static SmallVector<uint8_t, 64> hashSHA512(StringRef Data, bool SHA384) {
  static const uint64_t K[80] = {
      0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f,
      0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019,
      0x923f82a4af194f9b, 0xab1c5ed5da6d8118, 0xd807aa98a3030242,
      0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
      0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235,
      0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3,
      0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65, 0x2de92c6f592b0275,
      0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
      0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f,
      0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725,
      0x06ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc,
      0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
      0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6,
      0x92722c851482353b, 0xa2bfe8a14cf10364, 0xa81a664bbc423001,
      0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218,
      0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
      0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99,
      0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb,
      0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3, 0x748f82ee5defb2fc,
      0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
      0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915,
      0xc67178f2e372532b, 0xca273eceea26619c, 0xd186b8c721c0c207,
      0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba,
      0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
      0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc,
      0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a,
      0x5fcb6fab3ad6faec, 0x6c44198c4a475817};
  static const uint64_t Init512[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b,
                                      0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
                                      0x510e527fade682d1, 0x9b05688c2b3e6c1f,
                                      0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
  static const uint64_t Init384[8] = {0xcbbb9d5dc1059ed8, 0x629a292a367cd507,
                                      0x9159015a3070dd17, 0x152fecd8f70e5939,
                                      0x67332667ffc00b31, 0x8eb44a8768581511,
                                      0xdb0c2e0d64f98fa7, 0x47b5481dbefa4fa4};

  uint64_t H[8];
  llvm::copy(SHA384 ? Init384 : Init512, H);
  auto Block = [&](const uint8_t *P) {
    uint64_t W[80];
    for (unsigned I = 0; I != 16; ++I)
      W[I] = support::endian::read64be(P + 8 * I);
    for (unsigned I = 16; I != 80; ++I) {
      uint64_t X = W[I - 15], Y = W[I - 2];
      W[I] = W[I - 16] + (llvm::rotr(X, 1) ^ llvm::rotr(X, 8) ^ (X >> 7)) +
             W[I - 7] + (llvm::rotr(Y, 19) ^ llvm::rotr(Y, 61) ^ (Y >> 6));
    }
    uint64_t V[8];
    llvm::copy(H, V);
    for (unsigned I = 0; I != 80; ++I) {
      uint64_t A = V[0], B = V[1], C = V[2], E = V[4], F = V[5], G = V[6];
      uint64_t T1 =
          V[7] + (llvm::rotr(E, 14) ^ llvm::rotr(E, 18) ^ llvm::rotr(E, 41)) +
          ((E & F) ^ (~E & G)) + K[I] + W[I];
      uint64_t T2 =
          (llvm::rotr(A, 28) ^ llvm::rotr(A, 34) ^ llvm::rotr(A, 39)) +
          ((A & B) ^ (A & C) ^ (B & C));
      std::copy_backward(V, V + 7, V + 8);
      V[4] += T1;
      V[0] = T1 + T2;
    }
    for (unsigned I = 0; I != 8; ++I)
      H[I] += V[I];
  };

  ArrayRef<uint8_t> Rest = arrayRefFromStringRef(Data);
  for (; Rest.size() >= 128; Rest = Rest.drop_front(128))
    Block(Rest.data());
  // The rest, a 1 bit, and the length in bits in the last 16 bytes.
  uint8_t Last[256] = {};
  llvm::copy(Rest, Last);
  Last[Rest.size()] = 0x80;
  const unsigned Size = Rest.size() < 112 ? 128 : 256;
  support::endian::write64be(Last + Size - 8, uint64_t(Data.size()) * 8);
  Block(Last);
  if (Size == 256)
    Block(Last + 128);

  SmallVector<uint8_t, 64> Result(SHA384 ? 48 : 64);
  for (unsigned I = 0; I != Result.size() / 8; ++I)
    support::endian::write64be(&Result[8 * I], H[I]);
  return Result;
}

/// The CodeView file number of a source buffer.
unsigned MasmParser::getDebugFile(unsigned Buffer) {
  unsigned &File = DebugFileOfBuffer[Buffer];
  if (File)
    return File;
  const MemoryBuffer *MB = SrcMgr.getMemoryBuffer(Buffer);
  SmallString<256> Path(MB->getBufferIdentifier());
  if (Path != "<stdin>") {
    sys::fs::make_absolute(Path);
    sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
    sys::path::native(Path);
    // ML-PATHMAP: llvm-ml -fdebug-prefix-map / /pathmap.
    getContext().remapDebugPath(Path);
  }
  auto [It, Inserted] = DebugFiles.try_emplace(Path, DebugFiles.size() + 1);
  File = It->second;
  if (Inserted) {
    SmallVector<uint8_t, 64> Hash;
    switch (DebugInfo->Checksum) {
    case MasmDebugInfoOptions::MD5:
      llvm::append_range(Hash,
                         MD5::hash(arrayRefFromStringRef(MB->getBuffer())));
      break;
    case MasmDebugInfoOptions::SHA256:
      llvm::append_range(Hash,
                         SHA256::hash(arrayRefFromStringRef(MB->getBuffer())));
      break;
    case MasmDebugInfoOptions::SHA384:
    case MasmDebugInfoOptions::SHA512:
      Hash = hashSHA512(MB->getBuffer(),
                        DebugInfo->Checksum == MasmDebugInfoOptions::SHA384);
      break;
    }
    // The CodeView context keeps a reference to the checksum.
    auto *Mem = static_cast<uint8_t *>(getContext().allocate(Hash.size(), 1));
    llvm::copy(Hash, Mem);
    Out.emitCVFileDirective(File, Path, ArrayRef(Mem, Hash.size()),
                            DebugInfo->Checksum);
  }
  return File;
}

/// Record the line of \p Loc for the code emitted next. What a macro expands
/// to has the line of the outermost invocation.
void MasmParser::emitDebugLine(SMLoc Loc) {
  if (!DebugInfo || !DebugInfo->Lines)
    return;
  MCSection *Section = Out.getCurrentSection().first;
  if (!Section)
    return;

  if (!ActiveMacros.empty())
    Loc = ActiveMacros.front()->DebugLoc;
  unsigned Buffer = SrcMgr.FindBufferContainingLoc(Loc);
  // The text of an expanded text macro is a buffer of its own.
  while (Buffer) {
    StringRef Name = SrcMgr.getMemoryBuffer(Buffer)->getBufferIdentifier();
    if (Name != "<instantiation>" && Name != "<expansion>")
      break;
    Loc = SrcMgr.getParentIncludeLoc(Buffer);
    Buffer = Loc.isValid() ? SrcMgr.FindBufferContainingLoc(Loc) : 0;
  }
  if (!Buffer)
    return;

  unsigned File = getDebugFile(Buffer);
  unsigned Line = SrcMgr.FindLineNumber(Loc, Buffer);
  auto [It, Inserted] = DebugLineSections.try_emplace(Section);
  DebugLineSection &S = It->second;
  if (Inserted) {
    S.Section = Section;
    S.FuncId = DebugLineSections.size() - 1;
    S.Begin = getContext().createTempSymbol();
    Out.emitLabel(S.Begin);
    Out.emitCVFuncIdDirective(S.FuncId);
  }
  if (S.File == File && S.Line == Line)
    return;
  S.File = File;
  S.Line = Line;
  Out.emitCVLocDirective(S.FuncId, File, Line, /*Column=*/0,
                         /*PrologueEnd=*/false, /*IsStmt=*/true, StringRef(),
                         Loc);
}

void MasmParser::noteMasmProcStart(MCSymbol *Proc, SMLoc Loc) {
  // ML64.EXE: a label with the address of a procedure that follows has the type
  // of a function too.
  if (getContext().getTargetOptions().X86MasmEncoding)
    for (MCSymbol *Label : LabelsBeforeProc) {
      int64_t Distance;
      if (Label->isInSection() &&
          &Label->getSection() == Out.getCurrentSection().first &&
          MCBinaryExpr::createSub(MCSymbolRefExpr::create(Proc, getContext()),
                                  MCSymbolRefExpr::create(Label, getContext()),
                                  getContext())
              ->evaluateAsAbsolute(Distance, Out.getAssemblerPtr()) &&
          !Distance)
        static_cast<MCSymbolCOFF *>(Label)->setType(
            COFF::IMAGE_SYM_DTYPE_FUNCTION << COFF::SCT_COMPLEX_TYPE_SHIFT);
    }
  LabelsBeforeProc.clear();

  OpenProcs.push_back(std::move(NextProc));
  NextProc = MasmProcedure();
  MasmProcedure &Open = OpenProcs.back();
  Open.Index = ProcLabels.size();
  ProcLabels.push_back({Open.Name, {}});
  if (FirstPass && Open.Index < FirstPass->ProcLabels.size() &&
      FirstPass->ProcLabels[Open.Index].Proc == Open.Name) {
    // A reference before the label is to it, not to a global one of the same
    // name.
    auto IsLocalLabel = [&](const MCSymbol *Sym) {
      return any_of(ArrayRef(OpenProcs).drop_back(), [&](const auto &Proc) {
        return any_of(Proc.Labels, [&](auto &L) { return L.first == Sym; });
      });
    };
    for (StringRef Name : FirstPass->ProcLabels[Open.Index].Labels) {
      MCSymbol *Outer = getContext().lookupSymbol(Name);
      if (Outer &&
          (!Outer->isUndefined() || Outer->isVariable() ||
           static_cast<MCSymbolCOFF *>(Outer)->isExternal() ||
           any_of(Open.Labels, [&](auto &L) { return L.first == Outer; })) &&
          !IsLocalLabel(Outer))
        continue;
      getContext().rebindSymbolName(Name, nullptr);
      Open.Labels.emplace_back(getContext().parseSymbol(Name), Outer);
      LocalLabels.try_emplace(Name, Loc);
    }
  }
  if (!DebugInfo || !DebugInfo->Lines)
    return;
  emitDebugLine(Loc);
  OpenDebugProcs.push_back(DebugProcs.size());
  DebugProc &P = DebugProcs.emplace_back();
  P.Sym = Proc;
  P.Name = OpenProcs.back().Name;
  P.Language = OpenProcs.back().Language;
  P.Far = OpenProcs.back().Far;
  P.IsExtern = is_contained(ExternNearLabels, Proc);
}

void MasmParser::noteMasmProcPrologEnd() {
  if (OpenDebugProcs.empty())
    return;
  DebugProc &P = DebugProcs[OpenDebugProcs.back()];
  if (P.PrologEnd || !P.Sym->isInSection() ||
      &P.Sym->getSection() != Out.getCurrentSection().first)
    return;
  P.PrologEnd = getContext().createTempSymbol();
  Out.emitLabel(P.PrologEnd);
}

void MasmParser::noteMasmProcEnd() {
  assert(!OpenProcs.empty() && "ENDP without PROC");
  MasmProcedure Proc = std::move(OpenProcs.back());
  OpenProcs.pop_back();
  // The names of its labels have their outer meaning again.
  for (auto [Label, Outer] : Proc.Labels)
    getContext().rebindSymbolName(Label->getName(), Outer);
  for (MCSymbol *Sym : Proc.ForwardRefs)
    if (Sym->isUndefined())
      noteReference(Sym);

  if (OpenDebugProcs.empty())
    return;
  DebugProc &P = DebugProcs[OpenDebugProcs.pop_back_val()];
  P.Variables = std::move(Proc.Variables);
  P.NumParams = Proc.NumParams;
  // A procedure that ends in another section has no size.
  if (!P.Sym->isInSection() ||
      &P.Sym->getSection() != Out.getCurrentSection().first)
    return;
  P.End = getContext().createTempSymbol();
  Out.emitLabel(P.End);
}

/// The CodeView type ML64.EXE gives the elements of data.
static unsigned getDebugDataType(StringRef Directive) {
  using codeview::SimpleTypeKind;
  return unsigned(
      StringSwitch<SimpleTypeKind>(Directive)
          .CasesLower({"db", "byte"}, SimpleTypeKind::UnsignedCharacter)
          .CaseLower("sbyte", SimpleTypeKind::SignedCharacter)
          .CasesLower({"dw", "word"}, SimpleTypeKind::UInt16Short)
          .CaseLower("sword", SimpleTypeKind::Int16Short)
          .CasesLower({"dd", "dword"}, SimpleTypeKind::UInt32Long)
          .CaseLower("sdword", SimpleTypeKind::Int32Long)
          .CasesLower({"df", "fword"}, SimpleTypeKind::Float48)
          .CasesLower({"dq", "qword"}, SimpleTypeKind::UInt64)
          .CaseLower("sqword", SimpleTypeKind::Int64)
          .CaseLower("real4", SimpleTypeKind::Float32)
          .CaseLower("real8", SimpleTypeKind::Float64)
          .CasesLower({"real10", "tbyte", "dt"}, SimpleTypeKind::Float80)
          .CaseLower("mmword", SimpleTypeKind::UInt64)
          .CasesLower({"oword", "xmmword"}, SimpleTypeKind::UInt128)
          .CasesLower({"ymmword", "zmmword"}, SimpleTypeKind::Void)
          .Default(SimpleTypeKind::None));
}

// The pieces of a CodeView type record. Contents start after the size and kind
// of the record, four-byte aligned.
template <typename T> static void addInt(SmallVectorImpl<char> &Buf, T Value) {
  char Bytes[sizeof(Value)];
  support::endian::write(Bytes, Value, endianness::little);
  Buf.append(Bytes, Bytes + sizeof(Value));
}

static void addNumber(SmallVectorImpl<char> &Buf, uint32_t Value) {
  using codeview::TypeLeafKind;
  if (Value < unsigned(TypeLeafKind::LF_NUMERIC)) {
    addInt(Buf, uint16_t(Value));
  } else {
    addInt(Buf, uint16_t(TypeLeafKind::LF_ULONG));
    addInt(Buf, Value);
  }
}

static void addName(SmallVectorImpl<char> &Buf, StringRef Str) {
  Str = Str.take_front(0x1000);
  Buf.append(Str.begin(), Str.end());
  Buf.push_back(0);
}

static void addPadding(SmallVectorImpl<char> &Buf) {
  for (unsigned N = offsetToAlignment(Buf.size(), Align(4)); N; --N)
    Buf.push_back(char(unsigned(codeview::TypeLeafKind::LF_PAD0) + N));
}

static void addMember(SmallVectorImpl<char> &Fields, uint32_t Type,
                      uint32_t Offset, StringRef Name) {
  using namespace codeview;
  addInt(Fields, uint16_t(TypeLeafKind::LF_MEMBER));
  addInt(Fields, uint16_t(MemberAccess::Public));
  addInt(Fields, Type);
  addNumber(Fields, Offset);
  addName(Fields, Name);
  addPadding(Fields);
}

/// The type index of a record with these contents.
unsigned MasmParser::addDebugTypeRecord(codeview::TypeLeafKind Kind,
                                        SmallVectorImpl<char> &Contents) {
  addPadding(Contents);
  SmallString<128> Record;
  addInt(Record, uint16_t(Contents.size() + 2));
  addInt(Record, uint16_t(Kind));
  Record.append(Contents.begin(), Contents.end());
  auto [It, Inserted] = DebugTypeIndices.try_emplace(
      Record, codeview::TypeIndex::FirstNonSimpleIndex +
                  unsigned(DebugTypeIndices.size()));
  if (Inserted)
    DebugTypeRecords += Record;
  return It->second;
}

/// The number of a type with a record of its own, see DebugTypes.
unsigned MasmParser::getDebugTypeNumber(const DebugType &Type) {
  auto It = llvm::find_if(DebugTypes, [&](const DebugType &T) {
    return T.Kind == Type.Kind && T.Name == Type.Name &&
           T.Referent == Type.Referent && T.Far == Type.Far;
  });
  if (It == DebugTypes.end())
    It = DebugTypes.insert(It, Type);
  return FirstDebugType + unsigned(It - DebugTypes.begin());
}

unsigned MasmParser::getNamedDebugType(StringRef Name) {
  DebugType Type;
  Type.Kind = DebugType::Named;
  Type.Name = Name.lower();
  Type.Spelling = Name;
  return getDebugTypeNumber(Type);
}

unsigned MasmParser::getLabelDebugType(bool Far) {
  DebugType Type;
  Type.Kind = DebugType::Label;
  Type.Far = Far;
  return getDebugTypeNumber(Type);
}

unsigned MasmParser::getPointerDebugType(unsigned Referent, bool Far) {
  using namespace codeview;
  // ML64.EXE has a simple type for a pointer to a simple type other than void.
  if (is64Bit() && Referent < 0x100 &&
      Referent != unsigned(SimpleTypeKind::Void))
    return Referent | unsigned(Far ? SimpleTypeMode::FarPointer32
                                   : SimpleTypeMode::NearPointer64);
  DebugType Type;
  Type.Kind = DebugType::Pointer;
  Type.Referent = Referent;
  Type.Far = Far;
  return getDebugTypeNumber(Type);
}

/// The LF_STRUCTURE, also for a UNION and a RECORD, and its field list.
unsigned MasmParser::addDebugClass(StringRef Name, uint32_t Size,
                                   unsigned Count,
                                   SmallVectorImpl<char> &Fields) {
  using namespace codeview;
  const unsigned FieldList =
      addDebugTypeRecord(TypeLeafKind::LF_FIELDLIST, Fields);
  SmallString<64> Struct;
  addInt(Struct, uint16_t(Count));
  addInt(Struct, uint16_t(ClassOptions::Packed));
  addInt(Struct, uint32_t(FieldList));
  addInt(Struct, uint32_t(0)); // Base classes.
  addInt(Struct, uint32_t(0)); // Virtual function table.
  addNumber(Struct, Size);
  addName(Struct, Name);
  return addDebugTypeRecord(TypeLeafKind::LF_STRUCTURE, Struct);
}

/// Write the CodeView types of a STRUCT or UNION as ML.EXE does: the field
/// list and an LF_STRUCTURE. An array has the type of its elements.
/// \returns the type index of the structure.
unsigned MasmParser::addDebugStruct(const StructInfo &Structure) {
  struct Member {
    unsigned Type;
    uint64_t Offset;
    StringRef Name;
  };
  auto IsNested = [](const FieldInfo &Field) {
    return !Field.DebugType && Field.Contents.FT == FT_STRUCT;
  };
  auto TypeOf = [&](const FieldInfo &Field) {
    return IsNested(Field) ? addDebugStruct(Field.Contents.StructInfo.Structure)
                           : getDebugTypeIndex(Field.DebugType);
  };
  // (ML64.EXE counts the members of its own, not those it adds.)
  auto Write = [&](StringRef Name, uint64_t Size, ArrayRef<Member> Members,
                   unsigned OwnCount) {
    SmallString<256> Fields;
    unsigned Count = 0;
    for (const Member &M : Members) {
      // A record has at most 64 KiB; leave the rest of the fields out.
      if (Fields.size() > 0xE000)
        continue;
      ++Count;
      addMember(Fields, M.Type, M.Offset, M.Name);
    }
    return addDebugClass(Name, Size, std::min(Count, OwnCount), Fields);
  };
  unsigned OwnCount = 0;
  SmallVector<Member, 16> Members;
  for (size_t I = 0, E = Structure.Fields.size(); I != E; ++I) {
    const FieldInfo &Field = Structure.Fields[I];
    if (Field.Name.empty())
      continue;
    ++OwnCount;
    if (!IsNested(Field)) {
      Members.push_back({TypeOf(Field), Field.Offset, Field.Name});
      continue;
    }
    // ML64.EXE: a structure defined in this one lists its own fields and all
    // that follow it here; this one lists, after it, its fields too.
    const StructInfo &Nested = Field.Contents.StructInfo.Structure;
    SmallVector<Member, 8> Own;
    for (const FieldInfo &Inner : Nested.Fields)
      if (!Inner.Name.empty())
        Own.push_back({TypeOf(Inner), Inner.Offset, Inner.Name});
    SmallVector<Member, 16> List(Own.begin(), Own.end());
    for (size_t J = I + 1; J != E; ++J)
      if (!Structure.Fields[J].Name.empty())
        List.push_back({TypeOf(Structure.Fields[J]), Structure.Fields[J].Offset,
                        Structure.Fields[J].Name});
    Members.push_back({Write(Nested.Name, Nested.Size, List, Own.size()),
                       Field.Offset, Field.Name});
    Members.append(Own.begin(), Own.end());
  }
  return Write(Structure.Name, Structure.Size, Members, OwnCount);
}

/// A RECORD is a structure of bit fields.
unsigned MasmParser::addDebugRecord(const RecordInfo &Record) {
  using namespace codeview;
  const SimpleTypeKind Base = Record.Size == 1
                                  ? SimpleTypeKind::UnsignedCharacter
                              : Record.Size == 2 ? SimpleTypeKind::UInt16Short
                                                 : SimpleTypeKind::UInt32Long;
  SmallString<256> Fields;
  for (const RecordField &Field : Record.Fields) {
    SmallString<8> BitField;
    addInt(BitField, uint32_t(Base));
    addInt(BitField, uint8_t(Field.Width));
    addInt(BitField, uint8_t(Field.Shift));
    addMember(Fields, addDebugTypeRecord(TypeLeafKind::LF_BITFIELD, BitField),
              /*Offset=*/0, Field.Name);
  }
  return addDebugClass(Record.Name, Record.Size, Record.Fields.size(), Fields);
}

unsigned MasmParser::addDebugProcType(MasmLanguage Language, bool Far,
                                      ArrayRef<FrameVariable> Params) {
  using namespace codeview;
  SmallString<32> Args;
  addInt(Args, uint32_t(Params.size()));
  for (const FrameVariable &V : Params)
    addInt(Args, uint32_t(getDebugTypeIndex(V.Type.DebugType)));
  const unsigned ArgList = addDebugTypeRecord(TypeLeafKind::LF_ARGLIST, Args);

  CallingConvention CC = CallingConvention::NearC;
  switch (Language) {
  case ML_NONE:
  case ML_C:
    CC = Far ? CallingConvention::FarC : CallingConvention::NearC;
    break;
  case ML_SYSCALL:
    CC = Far ? CallingConvention::FarSysCall : CallingConvention::NearSysCall;
    break;
  case ML_STDCALL:
    CC = Far ? CallingConvention::FarStdCall : CallingConvention::NearStdCall;
    break;
  case ML_PASCAL:
  case ML_FORTRAN:
  case ML_BASIC:
    CC = Far ? CallingConvention::FarPascal : CallingConvention::NearPascal;
    break;
  }
  SmallString<16> Type;
  addInt(Type, uint32_t(SimpleTypeKind::Void));
  addInt(Type, uint8_t(CC));
  addInt(Type, uint8_t(0)); // Options.
  addInt(Type, uint16_t(Params.size()));
  addInt(Type, uint32_t(ArgList));
  return addDebugTypeRecord(TypeLeafKind::LF_PROCEDURE, Type);
}

/// The type index of a type number, see DebugTypes; writes its record.
unsigned MasmParser::getDebugTypeIndex(unsigned Type) {
  using namespace codeview;
  if (Type < FirstDebugType)
    return Type;
  const size_t Number = Type - FirstDebugType;
  if (DebugTypes[Number].Index)
    return DebugTypes[Number].Index;

  const DebugType T = DebugTypes[Number]; // The vector can grow.
  SmallString<32> Contents;
  unsigned Index = 0;
  switch (T.Kind) {
  case DebugType::Label:
    addInt(Contents, uint16_t(T.Far ? 4 : 0));
    Index = addDebugTypeRecord(TypeLeafKind::LF_LABEL, Contents);
    break;
  case DebugType::Procedure: {
    const MasmPrototype &P = Prototypes[T.Referent];
    Index = addDebugProcType(P.Language, P.Far, P.Params);
    break;
  }
  case DebugType::Pointer: {
    // ML64.EXE: a pointer to the structure being written refers to its later
    // record; the pointer is patched when that one has its index.
    if (T.Referent >= FirstDebugType &&
        DebugTypes[T.Referent - FirstDebugType].Kind == DebugType::Named &&
        DebugTypes[T.Referent - FirstDebugType].InProgress) {
      addInt(Contents, uint32_t(~T.Referent)); // Unique until patched.
      addInt(Contents, uint32_t(is64Bit() ? PointerKind::Near64
                                : T.Far   ? PointerKind::Far32
                                          : PointerKind::Near32));
      Contents.append(6, 0);
      const size_t Offset = DebugTypeRecords.size() + 4;
      Index = addDebugTypeRecord(TypeLeafKind::LF_POINTER, Contents);
      PendingPointers.push_back({T.Referent, Offset});
      break;
    }
    const unsigned Referent = getDebugTypeIndex(T.Referent);
    // A structure the pointer is a member of can have written it meanwhile.
    if (DebugTypes[Number].Index)
      return DebugTypes[Number].Index;
    addInt(Contents, uint32_t(Referent));
    addInt(Contents, uint32_t(is64Bit() ? PointerKind::Near64
                              : T.Far   ? PointerKind::Far32
                                        : PointerKind::Near32));
    Contents.append(6, 0);
    Index = addDebugTypeRecord(TypeLeafKind::LF_POINTER, Contents);
    break;
  }
  case DebugType::Named: {
    auto RecordIt = Records.find(T.Name);
    if (RecordIt != Records.end()) {
      Index = addDebugRecord(RecordIt->second);
      break;
    }
    auto StructIt = Structs.find(T.Name);
    if (StructIt == Structs.end()) {
      // 'TYPEDEF PTR name' where nothing defines the name.
      Index = addDebugClass(T.Spelling, /*Size=*/0, /*Count=*/0, Contents);
      break;
    }
    if (T.InProgress) {
      // Its own field points to it. ML64.EXE refers to the later record, which
      // is not valid in a PDB; use a forward reference.
      addInt(Contents, uint16_t(0));
      addInt(Contents,
             uint16_t(ClassOptions::Packed | ClassOptions::ForwardReference));
      addInt(Contents, uint32_t(0)); // Fields.
      addInt(Contents, uint32_t(0));
      addInt(Contents, uint32_t(0));
      addNumber(Contents, 0);
      addName(Contents, StructIt->second.Name);
      return addDebugTypeRecord(TypeLeafKind::LF_STRUCTURE, Contents);
    }
    DebugTypes[Number].InProgress = true;
    Index = addDebugStruct(StructIt->second);
    DebugTypes[Number].InProgress = false;
    for (const auto &[Referent, Offset] : PendingPointers)
      if (Referent == Type)
        support::endian::write32le(&DebugTypeRecords[Offset], Index);
    llvm::erase_if(PendingPointers,
                   [&](const auto &P) { return P.first == Type; });
    break;
  }
  }
  return DebugTypes[Number].Index = Index;
}

bool MasmParser::isDebugTypeWritten(unsigned Type) const {
  return Type < FirstDebugType || DebugTypes[Type - FirstDebugType].Index;
}

/// Write .debug$S and, for /Zi, .debug$T.
void MasmParser::emitDebugInfo() {
  using namespace codeview;
  MCContext &Ctx = getContext();
  const MCObjectFileInfo *MOFI = Ctx.getObjectFileInfo();
  const Triple &TT = Ctx.getTargetTriple();

  // ML.EXE lists the source file also when it has no code.
  if (DebugInfo->Lines)
    getDebugFile(SrcMgr.getMainFileID());

  // What is about a COMDAT section goes into a .debug$S section of its own,
  // which the linker drops together with it. Here it is the key; everything
  // else has the key null.
  auto GroupOf = [](MCSection *Section) {
    auto *S = static_cast<MCSectionCOFF *>(Section);
    return S->getCharacteristics() & COFF::IMAGE_SCN_LNK_COMDAT ? S : nullptr;
  };
  SmallVector<MCSectionCOFF *, 4> Groups = {nullptr};
  SmallVector<std::pair<const DebugLineSection *, MCSymbol *>, 2> LineTables;
  for (auto &[Section, S] : DebugLineSections) {
    LineTables.emplace_back(&S, Out.endSection(Section));
    if (MCSectionCOFF *Group = GroupOf(Section))
      Groups.push_back(Group);
  }

  // Write the types of the procedures and the structures first; the symbols add
  // what else they need.
  if (DebugInfo->Symbols) {
    for (DebugProc &P : DebugProcs)
      if (P.End)
        // ML64.EXE: the declaration EXTERNDEF name:PROC gives the type.
        P.Type = P.IsExtern && !P.NumParams
                     ? getDebugTypeIndex(getLabelDebugType(/*Far=*/false))
                     : addDebugProcType(
                           P.Language, P.Far,
                           ArrayRef(P.Variables).take_front(P.NumParams));
    for (const DebugUDT &U : DebugUDTs)
      if (!U.IsTypedef)
        getDebugTypeIndex(U.Type);
    if (any_of(ExternNearLabels,
               [&](const MCSymbol *Sym) {
                 return none_of(DebugProcs,
                                [&](auto &P) { return P.Sym == Sym; });
               }) ||
        any_of(DebugLabels, [](const DebugLabel &L) { return !L.Far; }))
      getDebugTypeIndex(getLabelDebugType(/*Far=*/false));
    if (HasExternFar ||
        any_of(DebugLabels, [](const DebugLabel &L) { return L.Far; }))
      getDebugTypeIndex(getLabelDebugType(/*Far=*/true));
  }

  auto BeginSized = [&](unsigned SizeBytes) {
    MCSymbol *Begin = Ctx.createTempSymbol(), *End = Ctx.createTempSymbol();
    Out.emitAbsoluteSymbolDiff(End, Begin, SizeBytes);
    Out.emitLabel(Begin);
    return End;
  };
  auto BeginRecord = [&](SymbolKind Kind) {
    MCSymbol *End = BeginSized(2);
    Out.emitInt16(unsigned(Kind));
    return End;
  };
  auto EmitName = [&](StringRef Name) {
    // A record has at most 64 KiB; keep well below.
    Out.emitBytes(Name.take_front(0x3000));
    Out.emitInt8(0);
  };

  auto EmitHeader = [&] {
    MCSymbol *RecordEnd = BeginRecord(SymbolKind::S_OBJNAME);
    Out.emitInt32(0); // Signature.
    EmitName(DebugInfo->ObjectName);
    Out.emitLabel(RecordEnd);

    RecordEnd = BeginRecord(SymbolKind::S_COMPILE3);
    Out.emitInt32(
        unsigned(SourceLanguage::Masm) |
        (DebugInfo->Symbols ? 0 : unsigned(CompileSym3Flags::NoDbgInfo)));
    Out.emitInt16(
        unsigned(TT.isArch64Bit() ? CPUType::X64 : CPUType::Intel80386));
    // Frontend and backend version; for the latter see
    // CodeViewDebug::emitCompilerInformation.
    for (unsigned Part :
         {LLVM_VERSION_MAJOR, LLVM_VERSION_MINOR, LLVM_VERSION_PATCH, 0})
      Out.emitInt16(Part);
    for (unsigned Part : {1000 * LLVM_VERSION_MAJOR + 10 * LLVM_VERSION_MINOR +
                              LLVM_VERSION_PATCH,
                          0, 0, 0})
      Out.emitInt16(Part);
    EmitName(DebugInfo->Producer);
    Out.emitLabel(RecordEnd);

    if (!DebugInfo->Symbols)
      return;
    RecordEnd = BeginRecord(SymbolKind::S_ENVBLOCK);
    Out.emitInt8(0); // Flags.
    EmitName("cwd");
    EmitName(DebugInfo->WorkingDir);
    EmitName("exe");
    EmitName(DebugInfo->Executable);
    EmitName("src");
    EmitName(DebugInfo->SourceName);
    Out.emitInt8(0); // The end of the list.
    Out.emitLabel(RecordEnd);
  };

  // The end of a label, data or procedure record: where it is, and its name.
  auto EmitAddress = [&](const MCSymbol *Sym) {
    Out.emitCOFFSecRel32(Sym, /*Offset=*/0);
    Out.emitCOFFSectionIndex(Sym);
  };
  const unsigned FarFlag = unsigned(ProcSymFlags::HasFRET);
  auto EmitLabel = [&](const DebugLabel &L) {
    MCSymbol *RecordEnd = BeginRecord(SymbolKind::S_LABEL32);
    EmitAddress(L.Sym);
    Out.emitInt8(L.Far && !is64Bit() ? FarFlag : 0);
    EmitName(L.Name);
    Out.emitLabel(RecordEnd);
  };
  auto EmitFrameVariable = [&](const FrameVariable &V) {
    MCSymbol *RecordEnd = BeginRecord(TT.isArch64Bit() ? SymbolKind::S_REGREL32
                                                       : SymbolKind::S_BPREL32);
    Out.emitInt32(V.Offset);
    Out.emitInt32(getDebugTypeIndex(V.Type.DebugType));
    if (TT.isArch64Bit())
      Out.emitInt16(unsigned(RegisterId::RBP));
    EmitName(V.Name);
    Out.emitLabel(RecordEnd);
  };
  // The procedure whose scope has the label, or -1.
  auto ProcOfLabel = [&](const DebugLabel &L) {
    if (L.Proc == -1 || !DebugProcs[L.Proc].End ||
        &DebugProcs[L.Proc].Sym->getSection() != &L.Sym->getSection())
      return -1;
    return L.Proc;
  };

  auto EmitSymbols = [&](MCSectionCOFF *Group) {
    auto InGroup = [&](const MCSymbol *Sym) {
      return Sym->isInSection() && GroupOf(&Sym->getSection()) == Group;
    };
    for (const DebugData &D : DebugDatas) {
      if (!InGroup(D.Sym))
        continue;
      MCSymbol *RecordEnd =
          BeginRecord(static_cast<MCSymbolCOFF *>(D.Sym)->isExternal()
                          ? SymbolKind::S_GDATA32
                          : SymbolKind::S_LDATA32);
      Out.emitInt32(getDebugTypeIndex(D.Type));
      EmitAddress(D.Sym);
      EmitName(D.Name);
      Out.emitLabel(RecordEnd);
    }
    for (auto [Index, P] : enumerate(DebugProcs)) {
      if (!P.End || !InGroup(P.Sym))
        continue;
      MCSymbol *RecordEnd =
          BeginRecord(static_cast<MCSymbolCOFF *>(P.Sym)->isExternal()
                          ? SymbolKind::S_GPROC32
                          : SymbolKind::S_LPROC32);
      Out.emitInt32(0); // Parent, end and next: the linker's.
      Out.emitInt32(0);
      Out.emitInt32(0);
      Out.emitAbsoluteSymbolDiff(P.End, P.Sym, 4);
      if (P.PrologEnd)
        Out.emitAbsoluteSymbolDiff(P.PrologEnd, P.Sym, 4);
      else
        Out.emitInt32(0);
      Out.emitAbsoluteSymbolDiff(P.End, P.Sym, 4);
      Out.emitInt32(P.Type);
      EmitAddress(P.Sym);
      Out.emitInt8(P.Far ? FarFlag : 0);
      EmitName(P.Name);
      Out.emitLabel(RecordEnd);
      for (const FrameVariable &V : P.Variables)
        EmitFrameVariable(V);
      for (const DebugLabel &L : DebugLabels)
        if (InGroup(L.Sym) && ProcOfLabel(L) == int(Index))
          EmitLabel(L);
      Out.emitLabel(BeginRecord(SymbolKind::S_END));
    }
    for (const DebugLabel &L : DebugLabels)
      if (InGroup(L.Sym) && ProcOfLabel(L) == -1)
        EmitLabel(L);
    // The procedures of COMDAT sections come later, but their types are used.
    if (Group)
      return;
    for (const DebugData &D : DebugDatas)
      getDebugTypeIndex(D.Type);
    for (const DebugProc &P : DebugProcs)
      if (P.End)
        for (const FrameVariable &V : P.Variables)
          getDebugTypeIndex(V.Type.DebugType);
    auto EmitUDT = [&](StringRef Name, unsigned Type) {
      MCSymbol *RecordEnd = BeginRecord(SymbolKind::S_UDT);
      Out.emitInt32(getDebugTypeIndex(Type));
      EmitName(Name);
      Out.emitLabel(RecordEnd);
    };
    for (unsigned Type : DebugExternTypes)
      getDebugTypeIndex(Type);
    // ML.EXE leaves a TYPEDEF out if nothing has written its type.
    for (const DebugUDT &U : DebugUDTs)
      if (!U.IsTypedef || isDebugTypeWritten(U.Type))
        EmitUDT(U.Name, U.Type);
    for (auto [Number, T] : enumerate(DebugTypes))
      if (T.Kind == DebugType::Named && T.Index && !Records.count(T.Name) &&
          !Structs.count(T.Name))
        EmitUDT(T.Spelling, FirstDebugType + Number);
  };

  auto *MainSection =
      static_cast<MCSectionCOFF *>(MOFI->getCOFFDebugSymbolsSection());
  // ML.EXE: the debug sections have the alignment 1 (their records are
  // aligned within).
  SmallVector<MCSection *, 4> DebugSections;
  auto AlignOne = make_scope_exit([&] {
    for (MCSection *S : DebugSections)
      S->setAlignment(Align(1));
  });
  for (MCSectionCOFF *Group : Groups) {
    Out.switchSection(Group ? Ctx.getAssociativeCOFFSection(
                                  MainSection, Group->getCOMDATSymbol())
                            : MainSection);
    DebugSections.push_back(Out.getCurrentSectionOnly());
    Out.emitValueToAlignment(Align(4));
    Out.emitInt32(COFF::DEBUG_SECTION_MAGIC);

    if (!Group || DebugInfo->Symbols) {
      Out.emitInt32(unsigned(DebugSubsectionKind::Symbols));
      MCSymbol *SymbolsEnd = BeginSized(4);
      if (!Group)
        EmitHeader();
      if (DebugInfo->Symbols)
        EmitSymbols(Group);
      Out.emitLabel(SymbolsEnd);
      Out.emitValueToAlignment(Align(4));
    }

    for (auto [S, End] : LineTables)
      if (GroupOf(S->Section) == Group)
        Out.emitCVLinetableDirective(S->FuncId, S->Begin, End);
    if (!Group && DebugInfo->Lines) {
      Out.emitCVFileChecksumsDirective();
      Out.emitCVStringTableDirective();
    }
  }

  if (DebugTypeRecords.empty())
    return;
  Out.switchSection(MOFI->getCOFFDebugTypesSection());
  DebugSections.push_back(Out.getCurrentSectionOnly());
  Out.emitValueToAlignment(Align(4));
  Out.emitInt32(COFF::DEBUG_SECTION_MAGIC);
  Out.emitBytes(DebugTypeRecords);
}

bool MasmParser::checkForValidSection() {
  if (!ParsingMSInlineAsm && !(getStreamer().getCurrentFragment() &&
                               getStreamer().getCurrentSectionOnly())) {
    Out.initSections(getTargetParser().getSTI());
    return Error(getTok().getLoc(),
                 "expected section directive before assembly directive");
  }
  return false;
}

StringRef MasmParser::getRestOfLine(const char *Pos) const {
  const char *End = SrcMgr.getMemoryBuffer(CurBuffer)->getBufferEnd();
  assert(Pos <= End && "not in this buffer");
  return StringRef(Pos, End - Pos).take_until([](char C) {
    return C == '\n';
  });
}

std::string MasmParser::takeRestOfLine(const char *Pos, const char **EndPos) {
  std::string Text;
  while (true) {
    const StringRef Line = getRestOfLine(Pos);
    Text += Line.str();
    const SMLoc Parent = SrcMgr.getParentIncludeLoc(CurBuffer);
    if (Line.end() != SrcMgr.getMemoryBuffer(CurBuffer)->getBufferEnd() ||
        EndStatementAtEOFStack.back() || !Parent.isValid()) {
      jumpToLoc(SMLoc::getFromPointer(Line.end()), CurBuffer,
                EndStatementAtEOFStack.back());
      if (EndPos)
        *EndPos = Line.end();
      return Text;
    }
    // The text of a macro in the line: go on after its name.
    EndStatementAtEOFStack.pop_back();
    jumpToLoc(Parent, 0, EndStatementAtEOFStack.back());
    Pos = Parent.getPointer();
  }
}

void MasmParser::eatToEndOfLine() {
  if (Lexer.isNot(AsmToken::EndOfStatement) && Lexer.isNot(AsmToken::Eof))
    takeRestOfLine(getTok().getLoc().getPointer());
  eatToEndOfStatement();
}

/// ML-ECHO: the text of ECHO and %OUT from \p Pos: up to ';', a final '\' continues on the next line.
std::string MasmParser::takeMessage(const char *Pos) {
  std::string Message;
  while (true) {
    const char *End;
    const std::string Line = takeRestOfLine(Pos, &End);
    StringRef Text = StringRef(Line).split(';').first.rtrim();
    const bool IsContinued = Text.consume_back("\\");
    Message += Text.str();
    if (!IsContinued ||
        End == SrcMgr.getMemoryBuffer(CurBuffer)->getBufferEnd())
      break;
    Pos = getRestOfLine(End + 1).ltrim(" \t").data();
  }
  Lexer.Lex();
  return Message;
}

bool MasmParser::isConditionalDirective(StringRef Line) const {
  const std::string Name =
      Line.take_while([](char C) { return isAlnum(C) || C == '_'; }).lower();
  auto It = DirectiveKindMap.find(Name);
  if (It == DirectiveKindMap.end())
    return false;
  switch (It->getValue()) {
  case DK_IF:
  case DK_IFE:
  case DK_IFB:
  case DK_IFNB:
  case DK_IFDEF:
  case DK_IFNDEF:
  case DK_IFDIF:
  case DK_IFDIFI:
  case DK_IFIDN:
  case DK_IFIDNI:
  case DK_ELSEIF:
  case DK_ELSEIFE:
  case DK_ELSEIFB:
  case DK_ELSEIFNB:
  case DK_ELSEIFDEF:
  case DK_ELSEIFNDEF:
  case DK_ELSEIFDIF:
  case DK_ELSEIFDIFI:
  case DK_ELSEIFIDN:
  case DK_ELSEIFIDNI:
  case DK_ELSE:
  case DK_ENDIF:
    return true;
  default:
    return false;
  }
}

/// Throw away the rest of the line for testing purposes.
void MasmParser::eatToEndOfStatement() {
  while (Lexer.isNot(AsmToken::EndOfStatement)) {
    if (Lexer.is(AsmToken::Eof)) {
      SMLoc ParentIncludeLoc = SrcMgr.getParentIncludeLoc(CurBuffer);
      if (ParentIncludeLoc == SMLoc()) {
        break;
      }

      EndStatementAtEOFStack.pop_back();
      jumpToLoc(ParentIncludeLoc, 0, EndStatementAtEOFStack.back());
    }

    Lexer.Lex();
  }

  // Eat EOL.
  if (Lexer.is(AsmToken::EndOfStatement))
    Lexer.Lex();
}

SmallVector<StringRef, 1>
MasmParser::parseStringRefsTo(AsmToken::TokenKind EndTok) {
  SmallVector<StringRef, 1> Refs;
  const char *Start = getTok().getLoc().getPointer();
  while (Lexer.isNot(EndTok)) {
    if (Lexer.is(AsmToken::Eof)) {
      SMLoc ParentIncludeLoc = SrcMgr.getParentIncludeLoc(CurBuffer);
      if (ParentIncludeLoc == SMLoc()) {
        break;
      }
      Refs.emplace_back(Start, getTok().getLoc().getPointer() - Start);

      EndStatementAtEOFStack.pop_back();
      jumpToLoc(ParentIncludeLoc, 0, EndStatementAtEOFStack.back());
      Lexer.Lex();
      Start = getTok().getLoc().getPointer();
    } else {
      Lexer.Lex();
    }
  }
  Refs.emplace_back(Start, getTok().getLoc().getPointer() - Start);
  return Refs;
}

std::string MasmParser::parseStringTo(AsmToken::TokenKind EndTok) {
  SmallVector<StringRef, 1> Refs = parseStringRefsTo(EndTok);
  std::string Str;
  for (StringRef S : Refs) {
    Str.append(S.str());
  }
  return Str;
}

StringRef MasmParser::parseStringToEndOfStatement() {
  const char *Start = getTok().getLoc().getPointer();

  while (Lexer.isNot(AsmToken::EndOfStatement) && Lexer.isNot(AsmToken::Eof))
    Lexer.Lex();

  const char *End = getTok().getLoc().getPointer();
  return StringRef(Start, End - Start);
}

/// Parse a paren expression and return it.
/// NOTE: This assumes the leading '(' has already been consumed.
///
/// parenexpr ::= expr)
///
bool MasmParser::parseParenExpr(const MCExpr *&Res, SMLoc &EndLoc) {
  if (parseExpression(Res))
    return true;
  EndLoc = Lexer.getTok().getEndLoc();
  if (getTok().is(AsmToken::EndOfStatement) || getTok().is(AsmToken::RBrac))
    return TokError("A2207:missing right parenthesis in expression");
  if (getTok().is(AsmToken::Comma))
    return TokError("A2008:syntax error : )");
  return parseRParen();
}

/// Parse a primary expression and return it.
///  primaryexpr ::= (parenexpr
///  primaryexpr ::= symbol
///  primaryexpr ::= number
///  primaryexpr ::= '.'
///  primaryexpr ::= ~,+,-,'not','high',... operand
///  primaryexpr ::= string
///          (a string is interpreted as a 64-bit number in big-endian base-256)
bool MasmParser::parsePrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc,
                                  AsmTypeInfo *TypeInfo) {
  SMLoc FirstTokenLoc = getLexer().getLoc();
  AsmToken::TokenKind FirstTokenKind = Lexer.getKind();
  switch (FirstTokenKind) {
  default:
    return TokError("unknown token in expression");
  // If we have an error assume that we've already handled it.
  case AsmToken::Error:
    return true;
  case AsmToken::Dollar:
  case AsmToken::At:
  case AsmToken::Identifier: {
    if (FirstTokenKind == AsmToken::Identifier) {
      bool Found;
      int64_t Value;
      if (parseMasmRecordExpr(Value, Found) ||
          (!Found && parseMasmSizeOperator(Value, Found)))
        return true;
      if (Found) {
        Res = MCConstantExpr::create(Value, getContext());
        EndLoc = getTok().getLoc();
        return false;
      }
      const MasmOperator Op = getMasmOperator(getTok().getString());
      if (isMasmPrefixOperator(Op))
        return parsePrefixOperand(Op, Res, EndLoc);
      // ML.EXE: an operator first; a data directive is no type.
      if (getMasmBinaryOperator(getTok()) != MasmOperator::None)
        return TokError("A2016:expression expected");
      if (isMasmShortDataDirective(getTok().getString()))
        return TokError("A2008:syntax error : " + getTok().getString());
      // SIZEOF of a name that is never defined.
      if (FirstPass && StringSwitch<bool>(getTok().getString().lower())
                           .Cases({"type", "size", "sizeof"}, true)
                           .Cases({"length", "lengthof"}, true)
                           .Default(false)) {
        AsmToken Next[2];
        const size_t Read = Lexer.peekTokens(Next);
        const bool InParens = Read == 2 && Next[0].is(AsmToken::LParen);
        if (Read && Next[InParens].is(AsmToken::Identifier)) {
          const StringRef Name = Next[InParens].getString();
          const MCSymbol *Known = Ctx.lookupSymbol(Name);
          const MCSymbol *Later = FirstPass->Ctx.lookupSymbol(Name);
          AsmTypeInfo Type;
          if (Name != "$" && Name != "@@" && lookUpType(Name, Type) &&
              !findKnownType(Name) && !Name.contains('.') &&
              !Name.starts_with("@") && !Variables.contains(Name.lower()) &&
              !Records.contains(Name.lower()) &&
              !RecordFields.contains(Name.lower()) &&
              getMasmOperator(Name) == MasmOperator::None &&
              (!Known || isNeverDefined(Known)) &&
              (!Later || FirstPass->isNeverDefined(Later))) {
            const SMLoc NameLoc = Next[InParens].getLoc();
            Lex();
            if (InParens)
              Lex();
            MCRegister Reg;
            SMLoc StartLoc, RegEndLoc;
            if (getTargetParser()
                    .tryParseRegister(Reg, StartLoc, RegEndLoc)
                    .isSuccess())
              return Error(NameLoc, "A2009:syntax error in expression");
            return Error(NameLoc, "A2006:undefined symbol : " + Name);
          }
        }
      }
      if (expandMasmForwardText())
        return parsePrimaryExpr(Res, EndLoc, TypeInfo);
      if (getTok().getString().equals_insensitive("offset")) {
        // In data: the address, like the name alone.
        const SMLoc OffsetLoc = getTok().getLoc();
        Lex();
        if (parsePrimaryExpr(Res, EndLoc, TypeInfo))
          return true;
        // ML64.EXE: only of an address.
        MCValue Value;
        if (is64Bit() &&
            (isa<MCConstantExpr>(Res) ||
             (Res->evaluateAsRelocatable(Value, nullptr) &&
              Value.getAddSym() &&
              isMasmExternalConstant(Value.getAddSym()->getName()))))
          return Error(OffsetLoc, "A2098:invalid operand for OFFSET");
        return false;
      }
    }
    StringRef Identifier;
    if (parseIdentifier(Identifier)) {
      // We may have failed but $ may be a valid token.
      if (getTok().is(AsmToken::Dollar)) {
        if (Lexer.getMAI().getDollarIsPC()) {
          Lex();
          // This is a '$' reference, which references the current PC.  Emit a
          // temporary label to the streamer and refer to it.
          if (checkForValidSection())
            return true;
          MCSymbol *Sym = Ctx.createTempSymbol();
          Out.emitLabel(Sym);
          Res = MCSymbolRefExpr::create(Sym, getContext());
          EndLoc = FirstTokenLoc;
          return false;
        }
        return Error(FirstTokenLoc, "invalid token in expression");
      }
    }
    // ML64.EXE: a lone '$' (lexed as an identifier) is the location counter;
    // without X86MasmEncoding it stays a symbol named '$'. In code it is a
    // LABEL-class symbol '$$<offset as 6 hex digits>' (lea rax, $ relocates
    // against it): created as '$$.<n>', renamed by WinCOFFObjectWriter once
    // the offset is final.
    if (Identifier == "$" && Lexer.getMAI().getDollarIsPC() &&
        getContext().getTargetOptions().X86MasmEncoding) {
      if (checkForValidSection())
        return true;
      MCSymbol *Sym;
      const MCSection *Sec = getStreamer().getCurrentSection().first;
      if (Sec && Sec->isText() &&
          Ctx.getObjectFileType() == MCContext::IsCOFF) {
        Sym = Ctx.getOrCreateSymbol("$$." + Twine(NumLocationLabels++));
        static_cast<MCSymbolCOFF *>(Sym)->setClass(
            COFF::IMAGE_SYM_CLASS_LABEL);
      } else {
        Sym = Ctx.createTempSymbol();
      }
      Out.emitLabel(Sym);
      Res = MCSymbolRefExpr::create(Sym, getContext());
      EndLoc = FirstTokenLoc;
      return false;
    }
    // ML64.EXE: SEG is no operator.
    if (is64Bit() && Identifier.equals_insensitive("seg") &&
        getTok().is(AsmToken::Identifier)) {
      eatToEndOfStatement();
      return Error(FirstTokenLoc, "A2206:missing operator in expression");
    }
    // IMAGEREL <symbol>: image-relative address (RVA) of the symbol;
    // IMAGE_REL_AMD64_ADDR32NB / IMAGE_REL_I386_DIR32NB.
    if (Identifier.equals_insensitive("imagerel")) {
      SMLoc OperandLoc = getTok().getLoc();
      if (parsePrimaryExpr(Res, EndLoc, nullptr))
        return true;
      const auto *SymRef = dyn_cast<MCSymbolRefExpr>(Res);
      if (!SymRef || SymRef->getSpecifier())
        return Error(OperandLoc, "expected symbol after IMAGEREL");
      Res = MCSymbolRefExpr::create(&SymRef->getSymbol(),
                                    MCSymbolRefExpr::VK_COFF_IMGREL32,
                                    getContext(), FirstTokenLoc);
      return false;
    }
    // Parse directional local label references.
    if (Identifier.equals_insensitive("@b") ||
        Identifier.equals_insensitive("@f")) {
      bool Before = Identifier.equals_insensitive("@b");
      MCSymbol *Sym = getContext().getDirectionalLocalSymbol(0, Before);
      if (Before && Sym->isUndefined())
        return Error(FirstTokenLoc, "Expected @@ label before @B reference");
      Res = MCSymbolRefExpr::create(Sym, getContext());
      return false;
    }

    EndLoc = SMLoc::getFromPointer(Identifier.end());

    // This is a symbol reference.
    StringRef SymbolName = Identifier;
    if (SymbolName.empty())
      return Error(getLexer().getLoc(), "expected a symbol reference");

    // Find the field offset if used.
    AsmFieldInfo Info;
    auto Split = SymbolName.split('.');
    if (Split.second.empty()) {
    } else {
      SymbolName = Split.first;
      if (SymbolName.empty())
        return Error(FirstTokenLoc, "expected a symbol reference");
      if (lookUpField(SymbolName, Split.second, Info)) {
        std::pair<StringRef, StringRef> BaseMember = Split.second.split('.');
        StringRef Base = BaseMember.first, Member = BaseMember.second;
        lookUpField(Base, Member, Info);
      } else if (findStruct(SymbolName)) {
        // This is actually a reference to a field offset.
        Res = MCConstantExpr::create(Info.Offset, getContext());
        return false;
      }
    }

    MCSymbol *Sym = getContext().getInlineAsmLabel(SymbolName);
    if (!Sym) {
      // If this is a built-in numeric value, treat it as a constant.
      auto BuiltinIt = BuiltinSymbolMap.find(SymbolName.lower());
      const BuiltinSymbol Symbol = (BuiltinIt == BuiltinSymbolMap.end())
                                       ? BI_NO_SYMBOL
                                       : BuiltinIt->getValue();
      if (Symbol != BI_NO_SYMBOL) {
        const MCExpr *Value = evaluateBuiltinValue(Symbol, FirstTokenLoc);
        if (Value) {
          Res = Value;
          return false;
        }
      }

      // Variables use case-insensitive symbol names; if this is a variable, we
      // find the symbol using its canonical name.
      auto VarIt = Variables.find(SymbolName.lower());
      if (VarIt != Variables.end())
        SymbolName = VarIt->second.Name;
      Sym = getContext().parseSymbol(SymbolName);
    }

    // If this is an absolute variable reference, substitute it now to preserve
    // semantics in the face of reassignment.
    if (Sym->isVariable()) {
      auto V = Sym->getVariableValue();
      bool DoInline = isa<MCConstantExpr>(V);
      if (auto TV = dyn_cast<MCTargetExpr>(V))
        DoInline = TV->inlineAssignedExpr();
      if (DoInline) {
        Res = Sym->getVariableValue();
        return false;
      }
    }
    if (Sym->isUndefined() && !ExternSymbols.count(Sym))
      if (const MCExpr *Value = findForwardConstant(SymbolName)) {
        if (ForwardConstantName.empty())
          ForwardConstantName = SymbolName;
        Res = Value;
        return false;
      }
    noteReference(Sym);
    noteReferenceAt(Sym, SymbolName, FirstTokenLoc);

    // Otherwise create a symbol ref.
    const MCExpr *SymRef =
        MCSymbolRefExpr::create(Sym, getContext(), FirstTokenLoc);
    if (Info.Offset) {
      Res = MCBinaryExpr::create(
          MCBinaryExpr::Add, SymRef,
          MCConstantExpr::create(Info.Offset, getContext()), getContext());
    } else {
      Res = SymRef;
    }
    if (TypeInfo) {
      if (Info.Type.Name.empty()) {
        if (const AsmTypeInfo *Known = findKnownType(Identifier))
          Info.Type = *Known;
      }

      *TypeInfo = Info.Type;
    }
    return false;
  }
  case AsmToken::BigNum:
    return TokError("literal value out of range for directive");
  case AsmToken::Integer: {
    const uint64_t IntVal = getTok().getIntVal();
    if (!is64Bit() && IntVal > UINT32_MAX) {
      // At the line that uses a text macro (X EQU 100000000h), as ML.EXE;
      // eaten, so that it does not start another statement.
      SMLoc Loc = getTok().getLoc();
      for (unsigned Buffer = SrcMgr.FindBufferContainingLoc(Loc); Buffer;) {
        StringRef Name = SrcMgr.getMemoryBuffer(Buffer)->getBufferIdentifier();
        if (Name != "<instantiation>" && Name != "<expansion>")
          break;
        const SMLoc Parent = SrcMgr.getParentIncludeLoc(Buffer);
        if (!Parent.isValid())
          break;
        Loc = Parent;
        Buffer = SrcMgr.FindBufferContainingLoc(Loc);
      }
      Lex();
      return Error(Loc, "literal value out of range for an expression");
    }
    Res = MasmConstant(/*Negative=*/false, IntVal).createExpr(getContext());
    EndLoc = Lexer.getTok().getEndLoc();
    Lex(); // Eat token.
    return false;
  }
  case AsmToken::String: {
    // MASM strings (used as constants) are interpreted as big-endian base-256.
    SMLoc ValueLoc = getTok().getLoc();
    std::string Value;
    if (parseEscapedString(Value))
      return true;
    if (Value.size() > 8)
      return Error(ValueLoc, "literal value out of range");
    uint64_t IntValue = 0;
    for (const unsigned char CharVal : Value)
      IntValue = (IntValue << 8) | CharVal;
    Res = MasmConstant(/*Negative=*/false, IntValue).createExpr(getContext());
    return false;
  }
  case AsmToken::Real:
    return TokError("real number in an expression");
  case AsmToken::Dot: {
    // '.' is the field operator of MASM, not the current location ('$'):
    // DD . is an error in ML.EXE (A2081). (Eaten, so that it does not start
    // another statement.)
    const SMLoc DotLoc = getTok().getLoc();
    Lex();
    // (ML.EXE: after '=', no expression.)
    const char *Before = DotLoc.getPointer();
    while (Before[-1] == ' ' || Before[-1] == '\t')
      --Before;
    if (Before[-1] == '=')
      return Error(DotLoc, "A2016:expression expected");
    return Error(DotLoc, "missing operand after unary operator '.'");
  }
  case AsmToken::LParen:
    Lex(); // Eat the '('.
    return parseParenExpr(Res, EndLoc);
  case AsmToken::LBrac:
    // ML.EXE: of a number, the number.
    Lex(); // Eat the '['.
    if (getTok().is(AsmToken::EndOfStatement))
      return TokError("A2207:missing right parenthesis in expression");
    if (parseExpression(Res))
      return true;
    if (getTok().is(AsmToken::EndOfStatement) || getTok().is(AsmToken::RParen))
      return TokError("A2207:missing right parenthesis in expression");
    EndLoc = getTok().getEndLoc();
    if (parseToken(AsmToken::RBrac, "expected ']' in brackets expression"))
      return true;
    if (getMasmBinaryOperator(getTok()) == MasmOperator::Mul)
      return Error(FirstTokenLoc, "A2026:constant expected");
    return false;
  case AsmToken::Minus:
    return parsePrefixOperand(MasmOperator::Minus, Res, EndLoc);
  case AsmToken::Plus:
    return parsePrefixOperand(MasmOperator::Plus, Res, EndLoc);
  case AsmToken::Tilde:
    return parsePrefixOperand(MasmOperator::Not, Res, EndLoc);
  }
}

/// Parse a prefix operator and its operand, which is everything that binds
/// tighter than the operator: NOT 1 + 2 is NOT 3.
bool MasmParser::parsePrefixOperand(MasmOperator Op, const MCExpr *&Res,
                                    SMLoc &EndLoc) {
  const SMLoc OpLoc = getTok().getLoc();
  Lex(); // Eat the operator.
  if (getTok().is(AsmToken::EndOfStatement))
    return Error(OpLoc, "A2081:missing operand after unary operator");
  if (parsePrimaryExpr(Res, EndLoc, nullptr) ||
      parseBinOpRHS(getMasmPrecedence(Op) + 1, Res, EndLoc))
    return true;
  // ML.EXE: HIGH, LOW and the others of an address (a label defined, not a
  // constant of EXTERN); LOWWORD is its 16-bit relocation in 32 bits.
  MCValue Reloc;
  if (Op != MasmOperator::Plus && Op != MasmOperator::Minus &&
      Op != MasmOperator::Not && !isa<MCConstantExpr>(Res) &&
      Res->evaluateAsRelocatable(Reloc, nullptr) && Reloc.getAddSym() &&
      !Reloc.getSubSym() && Reloc.getAddSym()->isDefined() &&
      !Reloc.getAddSym()->isVariable()) {
    switch (Op) {
    case MasmOperator::LowWord:
      if (!is64Bit())
        return false;
      return Error(OpLoc, "A2138:invalid data initializer");
    case MasmOperator::HighWord:
      return Error(OpLoc, "A2026:constant expected");
    case MasmOperator::High32:
    case MasmOperator::Low32:
      return Error(OpLoc, "A2105:HIGH and LOW require immediate operands");
    default:
      return Error(OpLoc, is64Bit()
                              ? "A2105:HIGH and LOW require immediate operands"
                              : "A2004:symbol type conflict");
    }
  }
  if (const auto *CE = dyn_cast<MCConstantExpr>(Res))
    Res = foldMasmPrefix(Op, MasmConstant::get(*CE)).createExpr(getContext());
  else
    Res = createMasmPrefixExpr(Op, Res, getContext());
  int64_t Value;
  if (!isa<MCConstantExpr>(Res) &&
      Res->evaluateAsAbsolute(Value, getStreamer().getAssemblerPtr()))
    Res = MCConstantExpr::create(Value, getContext());
  return false;
}

bool MasmParser::parseExpression(const MCExpr *&Res) {
  SMLoc EndLoc;
  return parseExpression(Res, EndLoc);
}

/// This function checks if the next token is <string> type or arithmetic.
/// string that begin with character '<' must end with character '>'.
/// otherwise it is arithmetics.
/// If the function returns a 'true' value,
/// the End argument will be filled with the last location pointed to the '>'
/// character.
/// As in ML64.EXE '<' and '>' nest, but not a '<' in quotes; '!' escapes any
/// character. With \p AllowsContinuation a line can end after a comma.
static bool isAngleBracketString(SMLoc &StrLoc, SMLoc &EndLoc,
                                 bool AllowsContinuation = false) {
  assert((StrLoc.getPointer() != nullptr) &&
         "Argument to the function cannot be a NULL value");
  const char *CharPtr = StrLoc.getPointer();
  unsigned Depth = 0;
  char Quote = 0, Last = 0;
  for (; *CharPtr != '\0'; ++CharPtr) {
    const char C = *CharPtr;
    if (C == '\n' || C == '\r') {
      if (!AllowsContinuation || Last != ',')
        return false;
      continue;
    }
    if (C == '!' && CharPtr[1] != '\0' && CharPtr[1] != '\n' &&
        CharPtr[1] != '\r') {
      ++CharPtr;
    } else if (C == '"' || C == '\'') {
      if (!Quote)
        Quote = C;
      else if (Quote == C)
        Quote = 0;
    } else if (C == '<' && !Quote) {
      ++Depth;
    } else if (C == '>' && --Depth == 0) {
      EndLoc = StrLoc.getFromPointer(CharPtr + 1);
      return true;
    }
    if (C != ' ' && C != '\t')
      Last = C;
  }
  return false;
}

/// creating a string without the escape characters '!'.
static std::string angleBracketString(StringRef BracketContents) {
  std::string Res;
  for (size_t Pos = 0; Pos < BracketContents.size(); Pos++) {
    if (BracketContents[Pos] == '!')
      Pos++;
    Res += BracketContents[Pos];
  }
  return Res;
}

bool MasmParser::parseTargetPrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc) {
  if (InDataInitializer && getTok().is(AsmToken::Identifier)) {
    // ML.EXE: A2032 (A2138 for a register alone).
    const AsmToken Tok = getTok();
    MCRegister Reg;
    SMLoc RegStart, RegEnd;
    if (getTargetParser().tryParseRegister(Reg, RegStart, RegEnd).isSuccess()) {
      const bool Alone = getTok().is(AsmToken::EndOfStatement) ||
                         getTok().is(AsmToken::Comma);
      // (Up to the end of the statement, which is not eaten.)
      while (getTok().isNot(AsmToken::EndOfStatement) &&
             getTok().isNot(AsmToken::Eof))
        Lex();
      if (Alone)
        return Error(Tok.getLoc(), "A2138:invalid data initializer");
      return Error(Tok.getLoc(), "invalid use of register '" +
                                     Tok.getString() + "' in data");
    }
  }
  return getTargetParser().parsePrimaryExpr(Res, EndLoc);
}

/// Parse an expression and return it.
///
///  expr ::= expr or,xor expr               -> lowest.
///  expr ::= expr and expr
///  expr ::= expr eq,ne,lt,le,gt,ge expr
///  expr ::= expr +,- expr
///  expr ::= expr *,/,mod,shl,shr expr      -> highest.
///  expr ::= primaryexpr
///
bool MasmParser::parseExpression(const MCExpr *&Res, SMLoc &EndLoc) {
  // Parse the expression.
  Res = nullptr;
  if (parseTargetPrimaryExpr(Res, EndLoc) ||
      parseBinOpRHS(1, Res, EndLoc))
    return true;

  // Try to constant fold it up front, if possible. Do not exploit
  // assembler here.
  int64_t Value;
  if (!isa<MCConstantExpr>(Res) && Res->evaluateAsAbsolute(Value))
    Res = MCConstantExpr::create(Value, getContext());

  return false;
}

bool MasmParser::parseParenExpression(const MCExpr *&Res, SMLoc &EndLoc) {
  Res = nullptr;
  return parseParenExpr(Res, EndLoc) || parseBinOpRHS(1, Res, EndLoc);
}

bool MasmParser::parseAbsoluteExpression(int64_t &Res) {
  const MCExpr *Expr;

  SMLoc StartLoc = Lexer.getLoc();
  if (parseExpression(Expr))
    return true;

  if (!Expr->evaluateAsAbsolute(Res, getStreamer().getAssemblerPtr())) {
    // ML.EXE: a name that is not defined is the only error.
    if (usesNeverDefined(Expr))
      return true;
    return Error(StartLoc, "expected absolute expression");
  }

  return false;
}

/// Parse all binary operators with precedence >= 'Precedence'.
/// Res contains the LHS of the expression on input.
bool MasmParser::parseBinOpRHS(unsigned Precedence, const MCExpr *&Res,
                               SMLoc &EndLoc) {
  while (true) {
    const SMLoc OpLoc = getTok().getLoc();
    const MasmOperator Op = getMasmBinaryOperator(getTok());
    if (!isOperator(getTok()) || getMasmPrecedence(Op) < Precedence)
      return false;

    Lex();

    // ML.EXE: no right operand.
    if (getTok().is(AsmToken::Comma) || getTok().is(AsmToken::EndOfStatement) ||
        getTok().is(AsmToken::RParen) || getTok().is(AsmToken::RBrac))
      return TokError("A2016:expression expected");

    const MCExpr *RHS;
    if (parseTargetPrimaryExpr(RHS, EndLoc) ||
        parseBinOpRHS(getMasmPrecedence(Op) + 1, RHS, EndLoc))
      return true;

    const auto *L = dyn_cast<MCConstantExpr>(Res);
    const auto *R = dyn_cast<MCConstantExpr>(RHS);
    if (L && R) {
      MasmConstant Value;
      StringRef ErrMsg;
      if (!foldMasmBinary(Op, MasmConstant::get(*L), MasmConstant::get(*R),
                          Value, ErrMsg))
        return Error(OpLoc, ErrMsg);
      Res = Value.createExpr(getContext());
      continue;
    }
    Res = createMasmBinaryExpr(Op, Res, RHS, getContext());
    // The difference of two labels can be known, and then has a sign.
    int64_t Value;
    if (Res->evaluateAsAbsolute(Value, getStreamer().getAssemblerPtr())) {
      MasmConstant Constant = MasmConstant::get(Value);
      if (getMasmPrecedence(Op) != getMasmPrecedence(MasmOperator::Eq))
        Constant.SizeInBytes = MasmConstant::Distance;
      Res = Constant.createExpr(getContext());
    }
  }
}

/// ParseStatement:
///   ::= % statement
///   ::= EndOfStatement
///   ::= Label* Directive ...Operands... EndOfStatement
///   ::= Label* Identifier OperandList* EndOfStatement
bool MasmParser::parseStatement(ParseStatementInfo &Info,
                                MCAsmParserSemaCallback *SI) {
  assert(!hasPendingError() && "parseStatement started with pending error");
  NumForwardTexts = 0;
  // Eat initial spaces and comments.
  while (Lexer.is(AsmToken::Space))
    Lex();
  const char *SourceLine =
      writesPreprocessed() ? startPreprocessedStatement() : nullptr;
  if (Lexer.is(AsmToken::EndOfStatement)) {
    // If this is a line comment we can drop it safely.
    if (getTok().getString().empty() || getTok().getString().front() == '\r' ||
        getTok().getString().front() == '\n')
      Out.addBlankLine();
    Lex();
    return false;
  }

  // ML-SKIPPED-TEXT: ML64.EXE reads a skipped line as any text; '%out x' is ECHO, '% out' is not.
  if (getTok().is(AsmToken::Percent) || TheCondState.Ignore) {
    const StringRef Line = getRestOfLine(getTok().getLoc().getPointer());
    const bool IsOut =
        Line.starts_with_insensitive("%out") &&
        (Line.size() == 4 || !(isAlnum(Line[4]) || Line[4] == '_' ||
                               Line[4] == '$' || Line[4] == '@' ||
                               Line[4] == '?'));
    if (TheCondState.Ignore &&
        (IsOut || !isConditionalDirective(Line.ltrim("% \t")))) {
      eatToEndOfLine();
      return false;
    }
    if (IsOut)
      return parseDirectiveEcho(getTok().getLoc(),
                                Line.drop_front(4).ltrim(" \t").data());
  }

  // If preceded by an expansion operator, first expand all text macros and
  // macro functions.
  // A line that is only '%', or expands to nothing (or to another '%'), is an
  // empty statement, as in ML.EXE.
  while (getTok().is(AsmToken::Percent)) {
    SMLoc ExpansionLoc = getTok().getLoc();
    // (/EP writes what is after the '%'.)
    if (SourceLine &&
        findSourceLine(ExpansionLoc, CurBuffer).second == CurBuffer)
      SourceLine = ExpansionLoc.getPointer() + 1;
    if (parseToken(AsmToken::Percent) || expandStatement(ExpansionLoc))
      return true;
    while (Lexer.is(AsmToken::Space))
      Lex();
    if (Lexer.is(AsmToken::EndOfStatement)) {
      if (!TheCondState.Ignore)
        PreprocessedLine = SourceLine;
      Lex();
      return false;
    }
  }

  // Statements always start with an identifier, unless we're dealing with a
  // processor directive (.386, .686, etc.) that lexes as a real.
  AsmToken ID = getTok();
  SMLoc IDLoc = ID.getLoc();
  StringRef IDVal;
  if (Lexer.is(AsmToken::HashDirective))
    return parseCppHashLineFilenameComment(IDLoc);
  if (Lexer.is(AsmToken::Dot)) {
    // Treat '.' as a valid identifier in this context.
    Lex();
    IDVal = ".";
  } else if (Lexer.is(AsmToken::Real)) {
    // Treat ".<number>" as a valid identifier in this context.
    IDVal = getTok().getString();
    Lex(); // always eat a token
    if (!IDVal.starts_with("."))
      return Error(IDLoc, "unexpected token at start of statement");
  } else if (parseIdentifier(IDVal, StartOfStatement)) {
    if (!TheCondState.Ignore) {
      Lex(); // always eat a token
      return Error(IDLoc, "unexpected token at start of statement");
    }
    IDVal = "";
  }

  // ML.EXE: a directive that needs a name before it; ML64.EXE: CODE is a
  // reserved word.
  if (!TheCondState.Ignore &&
      StringSwitch<bool>(IDVal.lower())
          .Cases({"typedef", "label", "record", "proto"}, true)
          .Default(false))
    return Error(IDLoc, "A2008:syntax error : " + IDVal);
  if (!TheCondState.Ignore && is64Bit() && IDVal.equals_insensitive("code") &&
      getTok().isNot(AsmToken::EndOfStatement))
    return TokError(getTok().is(AsmToken::Equal)
                        ? std::string("A2008:syntax error")
                        : "A2008:syntax error : " + getTok().getString().str());

  // Handle conditional assembly here before checking for skipping.  We
  // have to do this so that .endif isn't skipped in a ".if 0" block for
  // example.
  StringMap<DirectiveKind>::const_iterator DirKindIt =
      DirectiveKindMap.find(IDVal.lower());
  DirectiveKind DirKind = (DirKindIt == DirectiveKindMap.end())
                              ? DK_NO_DIRECTIVE
                              : DirKindIt->getValue();
  // ML.EXE: the processors before the 80386 are gone.
  if (!TheCondState.Ignore &&
      StringSwitch<bool>(IDVal.lower())
          .Cases({".186", ".286", ".286c", ".286p", ".8087", ".287"}, true)
          .Default(false)) {
    eatToEndOfStatement();
    return printError(IDLoc, "A2008:syntax error : .");
  }
  // ML.EXE: the unwind directives of ML64.EXE are syntax errors.
  if (!is64Bit() && !TheCondState.Ignore &&
      StringSwitch<bool>(IDVal.lower())
          .Cases({".pushreg", ".pushframe", ".setframe", ".savereg"}, true)
          .Cases({".savexmm128", ".allocstack", ".endprolog", ".8086"}, true)
          .Default(false)) {
    eatToEndOfStatement();
    // (After a PROC, ML.EXE names the '.'.)
    return printError(IDLoc, "A2008:syntax error : " +
                                 (SawProc || IDVal == ".8086"
                                      ? StringRef(".")
                                      : IDVal.drop_front()));
  }
  switch (DirKind) {
  default:
    break;
  case DK_IF:
  case DK_IFE:
    return parseDirectiveIf(IDLoc, DirKind);
  case DK_IFB:
    return parseDirectiveIfb(IDLoc, true);
  case DK_IFNB:
    return parseDirectiveIfb(IDLoc, false);
  case DK_IFDEF:
    return parseDirectiveIfdef(IDLoc, true);
  case DK_IFNDEF:
    return parseDirectiveIfdef(IDLoc, false);
  case DK_IFDIF:
    return parseDirectiveIfidn(IDLoc, /*ExpectEqual=*/false,
                               /*CaseInsensitive=*/false);
  case DK_IFDIFI:
    return parseDirectiveIfidn(IDLoc, /*ExpectEqual=*/false,
                               /*CaseInsensitive=*/true);
  case DK_IFIDN:
    return parseDirectiveIfidn(IDLoc, /*ExpectEqual=*/true,
                               /*CaseInsensitive=*/false);
  case DK_IFIDNI:
    return parseDirectiveIfidn(IDLoc, /*ExpectEqual=*/true,
                               /*CaseInsensitive=*/true);
  case DK_ELSEIF:
  case DK_ELSEIFE:
    return parseDirectiveElseIf(IDLoc, DirKind);
  case DK_ELSEIFB:
    return parseDirectiveElseIfb(IDLoc, true);
  case DK_ELSEIFNB:
    return parseDirectiveElseIfb(IDLoc, false);
  case DK_ELSEIFDEF:
    return parseDirectiveElseIfdef(IDLoc, true);
  case DK_ELSEIFNDEF:
    return parseDirectiveElseIfdef(IDLoc, false);
  case DK_ELSEIFDIF:
    return parseDirectiveElseIfidn(IDLoc, /*ExpectEqual=*/false,
                                   /*CaseInsensitive=*/false);
  case DK_ELSEIFDIFI:
    return parseDirectiveElseIfidn(IDLoc, /*ExpectEqual=*/false,
                                   /*CaseInsensitive=*/true);
  case DK_ELSEIFIDN:
    return parseDirectiveElseIfidn(IDLoc, /*ExpectEqual=*/true,
                                   /*CaseInsensitive=*/false);
  case DK_ELSEIFIDNI:
    return parseDirectiveElseIfidn(IDLoc, /*ExpectEqual=*/true,
                                   /*CaseInsensitive=*/true);
  case DK_ELSE:
    return parseDirectiveElse(IDLoc);
  case DK_ENDIF:
    return parseDirectiveEndIf(IDLoc);
  }

  // Ignore the statement if in the middle of inactive conditional
  // (e.g. ".if 0").
  if (TheCondState.Ignore) {
    eatToEndOfStatement();
    return false;
  }

  // ML-EP: what is gone after the first pass.
  if (SourceLine) {
    PreprocessedLine = SourceLine;
    switch (DirKind) {
    case DK_INCLUDE:
    case DK_REPEAT:
    case DK_WHILE:
    case DK_FOR:
    case DK_FORC:
    case DK_EXITM:
    case DK_ENDM:
    case DK_PURGE:
      cutPreprocessedLine(IDLoc);
      break;
    default:
      break;
    }
  }

  // FIXME: Recurse on local labels?

  // Check for a label.
  //   ::= identifier ':'
  //   ::= number ':'
  if (Lexer.is(AsmToken::Colon) && getTargetParser().isLabel(ID)) {
    if (checkForValidSection() || checkSymbolName(IDVal, IDLoc) ||
        emitPrologue(IDLoc))
      return true;

    // identifier ':'   -> Label.
    Lex();
    // identifier '::' -> label with global (not procedure-local) scope.
    const bool IsGlobalLabel = getTok().is(AsmToken::Colon);
    if (IsGlobalLabel)
      Lex();

    // Diagnose attempt to use '.' as a label.
    if (IDVal == ".")
      return Error(IDLoc, "invalid use of pseudo-symbol '.' as a label");

    // Diagnose attempt to use a variable as a label.
    //
    // FIXME: Diagnostics. Note the location of the definition as a label.
    // FIXME: This doesn't diagnose assignment to a symbol which has been
    // implicitly marked as external.
    MCSymbol *Sym;
    if (ParsingMSInlineAsm && SI) {
      StringRef RewrittenLabel =
          SI->LookupInlineAsmLabel(IDVal, getSourceManager(), IDLoc, true);
      assert(!RewrittenLabel.empty() &&
             "We should have an internal name here.");
      Info.AsmRewrites->emplace_back(AOK_Label, IDLoc, IDVal.size(),
                                     RewrittenLabel);
      IDVal = RewrittenLabel;
    }
    // Handle directional local labels
    if (IDVal == "@@") {
      Sym = Ctx.createDirectionalLocalSymbol(0);
    } else {
      Sym = getContext().parseSymbol(IDVal);
      if (!IsGlobalLabel)
        Sym = scopeLabel(Sym, IDVal);
      if (!IsGlobalLabel && !OpenProcs.empty())
        ProcLabels[OpenProcs.back().Index].Labels.push_back(IDVal);
    }

    // End of Labels should be treated as end of line for lexing
    // purposes but that information is not available to the Lexer who
    // does not understand Labels. This may cause us to see a Hash
    // here instead of a preprocessor line comment.
    if (getTok().is(AsmToken::Hash)) {
      std::string CommentStr = parseStringTo(AsmToken::EndOfStatement);
      Lexer.Lex();
      Lexer.UnLex(AsmToken(AsmToken::EndOfStatement, CommentStr));
    }

    // Consume any end of statement token, if present, to avoid spurious
    // addBlankLine calls().
    if (getTok().is(AsmToken::EndOfStatement)) {
      Lex();
    }

    // ML64.EXE (X86MasmEncoding, and always with /Zi): 'name:' is a LABEL-class
    // symbol, in the symbol table only when a relocation references it
    // (WinCOFFObjectWriter), which one of the debug information does.
    const bool DebugSymbol =
        DebugInfo && DebugInfo->Symbols && !Sym->isTemporary();
    if ((getContext().getTargetOptions().X86MasmEncoding || DebugSymbol) &&
        Ctx.getObjectFileType() == MCContext::IsCOFF && !Sym->isTemporary())
      static_cast<MCSymbolCOFF *>(Sym)->setClass(COFF::IMAGE_SYM_CLASS_LABEL);

    // Emit the label.
    if (!getTargetParser().isParsingMSInlineAsm())
      Out.emitLabel(Sym, IDLoc);
    if (!Sym->isTemporary())
      LabelsBeforeProc.push_back(Sym);
    if (DebugSymbol)
      DebugLabels.push_back({Sym, IDVal,
                             IsGlobalLabel || OpenDebugProcs.empty()
                                 ? -1
                                 : int(OpenDebugProcs.back())});
    return false;
  }

  // If macros are enabled, check to see if this is a macro instantiation.
  if (const MCAsmMacro *M = getContext().lookupMacro(IDVal.lower());
      M && !(getTok().is(AsmToken::Identifier) &&
             getTok().getString().equals_insensitive("macro"))) {
    AsmToken::TokenKind ArgumentEndTok = AsmToken::EndOfStatement;
    if (M->IsFunction && getTok().is(AsmToken::LParen)) {
      Lex(DoNotExpandMacros);
      ArgumentEndTok = AsmToken::RParen;
    }
    cutPreprocessedLine(IDLoc);
    return handleMacroEntry(M, IDLoc, ArgumentEndTok);
  }

  // Otherwise, we have a normal instruction or directive.

  if (DirKind != DK_NO_DIRECTIVE) {
    // There are several entities interested in parsing directives:
    //
    // 1. Asm parser extensions. For example, platform-specific parsers
    //    (like the ELF parser) register themselves as extensions.
    // 2. The target-specific assembly parser. Some directives are target
    //    specific or may potentially behave differently on certain targets.
    // 3. The generic directive parser implemented by this class. These are
    //    all the directives that behave in a target and platform independent
    //    manner, or at least have a default behavior that's shared between
    //    all targets and platforms.

    // Special-case handling of structure-end directives at higher priority,
    // since ENDS is overloaded as a segment-end directive.
    if (IDVal.equals_insensitive("ends") && StructInProgress.size() > 1 &&
        getTok().is(AsmToken::EndOfStatement)) {
      return parseDirectiveNestedEnds();
    }

    // First, check the extension directive map to see if any extension has
    // registered itself to parse this directive.
    std::pair<MCAsmParserExtension *, DirectiveHandler> Handler =
        ExtensionDirectiveMap.lookup(IDVal.lower());
    if (Handler.first)
      return (*Handler.second)(Handler.first, IDVal, IDLoc);

    // Next, let the target-specific assembly parser try.
    if (ID.isNot(AsmToken::Identifier))
      return false;

    ParseStatus TPDirectiveReturn = getTargetParser().parseDirective(ID);
    assert(TPDirectiveReturn.isFailure() == hasPendingError() &&
           "Should only return Failure iff there was an error");
    if (TPDirectiveReturn.isFailure())
      return true;
    if (TPDirectiveReturn.isSuccess())
      return false;

    // Finally, if no one else is interested in this directive, it must be
    // generic and familiar to this class.
    switch (DirKind) {
    default:
      break;
    case DK_ASCII:
      return parseDirectiveAscii(IDVal, false);
    case DK_ASCIZ:
    case DK_STRING:
      return parseDirectiveAscii(IDVal, true);
    case DK_BYTE:
    case DK_SBYTE:
    case DK_DB:
      return parseDirectiveValue(IDVal, 1);
    case DK_WORD:
    case DK_SWORD:
    case DK_DW:
      return parseDirectiveValue(IDVal, 2);
    case DK_DWORD:
    case DK_SDWORD:
    case DK_DD:
      return parseDirectiveValue(IDVal, 4);
    case DK_FWORD:
    case DK_DF:
      return parseDirectiveValue(IDVal, 6);
    case DK_QWORD:
    case DK_SQWORD:
    case DK_DQ:
      return parseDirectiveValue(IDVal, 8);
    case DK_REAL4:
      return parseDirectiveRealValue(IDVal, APFloat::IEEEsingle(), 4);
    case DK_REAL8:
      return parseDirectiveRealValue(IDVal, APFloat::IEEEdouble(), 8);
    case DK_REAL10:
      return parseDirectiveRealValue(IDVal, APFloat::x87DoubleExtended(), 10);
    case DK_STRUCT:
    case DK_UNION:
      return parseDirectiveNestedStruct(IDVal, DirKind);
    case DK_ENDS:
      return parseDirectiveNestedEnds();
    case DK_ALIGN:
      return parseDirectiveAlign();
    case DK_EVEN:
      return parseDirectiveEven();
    case DK_ORG:
      return parseDirectiveOrg();
    case DK_EXTERN:
      return parseDirectiveExtern();
    case DK_EXTERNDEF:
      return parseDirectiveExtern(/*IsDefinedHere=*/true);
    case DK_PUBLIC:
      return parseDirectiveSymbolAttribute(MCSA_Global);
    case DK_COMM:
      return parseMasmComm();
    case DK_SAFESEH:
      return parseDirectiveSafeSEH(IDLoc);
    case DK_COMMENT:
      return parseDirectiveComment(IDLoc);
    case DK_INCLUDE:
      return parseDirectiveInclude();
    case DK_REPEAT:
      return parseDirectiveRepeat(IDLoc, IDVal);
    case DK_WHILE:
      return parseDirectiveWhile(IDLoc);
    case DK_FOR:
      return parseDirectiveFor(IDLoc, IDVal);
    case DK_FORC:
      return parseDirectiveForc(IDLoc, IDVal);
    case DK_EXITM:
      Info.ExitValue = "";
      return parseDirectiveExitMacro(IDLoc, IDVal, *Info.ExitValue);
    case DK_ENDM:
      Info.ExitValue = "";
      return parseDirectiveEndMacro(IDVal);
    case DK_PURGE:
      return parseDirectivePurgeMacro(IDLoc);
    case DK_END:
      return parseDirectiveEnd(IDLoc);
    case DK_ERR:
      return parseDirectiveError(IDLoc);
    case DK_ERRB:
      return parseDirectiveErrorIfb(IDLoc, true);
    case DK_ERRNB:
      return parseDirectiveErrorIfb(IDLoc, false);
    case DK_ERRDEF:
      return parseDirectiveErrorIfdef(IDLoc, true);
    case DK_ERRNDEF:
      return parseDirectiveErrorIfdef(IDLoc, false);
    case DK_ERRDIF:
      return parseDirectiveErrorIfidn(IDLoc, /*ExpectEqual=*/false,
                                      /*CaseInsensitive=*/false);
    case DK_ERRDIFI:
      return parseDirectiveErrorIfidn(IDLoc, /*ExpectEqual=*/false,
                                      /*CaseInsensitive=*/true);
    case DK_ERRIDN:
      return parseDirectiveErrorIfidn(IDLoc, /*ExpectEqual=*/true,
                                      /*CaseInsensitive=*/false);
    case DK_ERRIDNI:
      return parseDirectiveErrorIfidn(IDLoc, /*ExpectEqual=*/true,
                                      /*CaseInsensitive=*/true);
    case DK_ERRE:
      return parseDirectiveErrorIfe(IDLoc, true);
    case DK_ERRNZ:
      return parseDirectiveErrorIfe(IDLoc, false);
    case DK_LOCAL:
      return parseDirectiveLocal();
    case DK_RADIX:
      return parseDirectiveRadix(IDLoc);
    case DK_ECHO:
      return parseDirectiveEcho(IDLoc);
    }

    return Error(IDLoc, "unknown directive");
  }

  auto IsTypeDirective = [](const AsmToken &Tok) {
    return Tok.is(AsmToken::Identifier) &&
           (Tok.getString().equals_insensitive("label") ||
            Tok.getString().equals_insensitive("typedef") ||
            Tok.getString().equals_insensitive("record"));
  };
  // We also check if this is allocating memory with user-defined type -
  // unless it is '<name> STRUCT|UNION|ENDS' (a redefinition of the type).
  auto IDIt = Structs.find(IDVal.lower());
  auto NextDirIt = DirectiveKindMap.find(getTok().getString().lower());
  // ML.EXE: data named like a type: a redefinition of a structure; of a
  // TYPEDEF, data of that type with a wrong value.
  if (getTok().is(AsmToken::Identifier) &&
      llvm::is_contained(MasmDataDirectives, getTok().getString().lower())) {
    if (IDIt != Structs.end())
      return Error(IDLoc, "A2005:symbol redefinition : " + IDVal);
    if (Typedefs.count(IDVal.lower())) {
      if (isMasmShortDataDirective(getTok().getString()))
        return TokError("A2008:syntax error : " + getTok().getString());
      return Error(getTok().getLoc(), "A2206:missing operator in expression");
    }
  }
  // ML.EXE: a TYPEDEF is a type at the start of a line, and no name.
  if (Typedefs.count(IDVal.lower())) {
    if (getTok().is(AsmToken::Equal))
      return TokError("A2008:syntax error");
    if (getTok().is(AsmToken::Identifier) &&
        StringSwitch<bool>(getTok().getString().lower())
            .Cases({"struct", "struc", "union", "record"}, true)
            .Cases({"equ", "textequ", "label", "proto"}, true)
            .Cases({"macro", "ends", "endp", "segment"}, true)
            .Default(false))
      return TokError("A2008:syntax error : " + getTok().getString());
  }
  // ML.EXE: a structure or record ends no procedure.
  if (getTok().is(AsmToken::Identifier) &&
      getTok().getString().equals_insensitive("endp") &&
      (IDIt != Structs.end() || Records.count(IDVal.lower())))
    return Error(IDLoc, "A1010:unmatched block nesting : " + IDVal);
  if (IDIt != Structs.end() && !IsTypeDirective(getTok()) &&
      !(getTok().is(AsmToken::Identifier) &&
        NextDirIt != DirectiveKindMap.end() &&
        (NextDirIt->second == DK_STRUCT || NextDirIt->second == DK_UNION ||
         NextDirIt->second == DK_ENDS)))
    return parseDirectiveStructValue(/*Structure=*/IDIt->getValue(), IDVal,
                                     IDLoc);
  // These have no directive of their own.
  auto FindWideType = [&](StringRef TypeName, QualifiedType &Type) {
    Type.Size = StringSwitch<unsigned>(TypeName)
                    .CaseLower("mmword", 8)
                    .CasesLower({"tbyte", "dt"}, 10)
                    .CasesLower({"oword", "xmmword"}, 16)
                    .CaseLower("ymmword", 32)
                    .CaseLower("zmmword", 64)
                    .Default(0);
    Type.Name = TypeName;
    Type.DebugType = getDebugDataType(TypeName);
    return Type.Size != 0;
  };
  QualifiedType UserType;
  if ((findDataType(IDVal, UserType) || FindWideType(IDVal, UserType)) &&
      !IsTypeDirective(getTok()) && NextDirIt == DirectiveKindMap.end())
    return parseTypedData(UserType, IDVal, StringRef(), IDLoc);

  // Non-conditional Microsoft directives sometimes follow their first argument.
  const AsmToken nextTok = getTok();
  const StringRef nextVal = nextTok.getString();
  const SMLoc nextLoc = nextTok.getLoc();

  const AsmToken afterNextTok = peekTok();

  // There are several entities interested in parsing infix directives:
  //
  // 1. Asm parser extensions. For example, platform-specific parsers
  //    (like the ELF parser) register themselves as extensions.
  // 2. The generic directive parser implemented by this class. These are
  //    all the directives that behave in a target and platform independent
  //    manner, or at least have a default behavior that's shared between
  //    all targets and platforms.

  getTargetParser().flushPendingInstructions(getStreamer());

  // Special-case handling of structure-end directives at higher priority, since
  // ENDS is overloaded as a segment-end directive.
  if (nextVal.equals_insensitive("ends") && StructInProgress.size() == 1) {
    Lex();
    return parseDirectiveEnds(IDVal, IDLoc);
  }

  // First, check the extension directive map to see if any extension has
  // registered itself to parse this directive.
  std::pair<MCAsmParserExtension *, DirectiveHandler> Handler =
      ExtensionDirectiveMap.lookup(nextVal.lower());
  if (Handler.first) {
    Lex();
    Lexer.UnLex(ID);
    return (*Handler.second)(Handler.first, nextVal, nextLoc);
  }

  if (nextTok.is(AsmToken::Identifier) && nextVal.equals_insensitive("proto")) {
    Lex();
    return parseDirectiveProto(IDVal, IDLoc);
  }

  // ML.EXE: without the argument.
  if (IsTypeDirective(nextTok) && afterNextTok.is(AsmToken::EndOfStatement)) {
    Lex();
    if (nextVal.equals_insensitive("label")) {
      FailedLabels.insert(IDVal.lower());
      return TokError("A2175:invalid qualified type");
    }
    if (nextVal.equals_insensitive("record"))
      return TokError("A2008:syntax error : in directive");
    // (A TYPEDEF of nothing is not an error.)
    Lex();
    return false;
  }
  // All of these have an argument that starts with an identifier.
  if (IsTypeDirective(nextTok) && afterNextTok.is(AsmToken::Identifier)) {
    Lex();
    if (nextVal.equals_insensitive("label"))
      return parseDirectiveLabel(IDVal, IDLoc);
    if (nextVal.equals_insensitive("typedef"))
      return parseDirectiveTypedef(IDVal, IDLoc);
    return parseDirectiveRecord(IDVal, IDLoc);
  }

  // If no one else is interested in this directive, it must be
  // generic and familiar to this class.
  DirKindIt = DirectiveKindMap.find(nextVal.lower());
  DirKind = (DirKindIt == DirectiveKindMap.end())
                ? DK_NO_DIRECTIVE
                : DirKindIt->getValue();
  switch (DirKind) {
  default:
    break;
  case DK_ASSIGN:
  case DK_EQU:
  case DK_TEXTEQU:
    Lex(DirKind == DK_TEXTEQU ? DoNotExpandMacros : ExpandMacros);
    return parseDirectiveEquate(nextVal, IDVal, DirKind, IDLoc);
  case DK_SUBSTR:
  case DK_SIZESTR:
  case DK_INSTR:
    Lex(DoNotExpandMacros);
    return parseDirectiveTextFunction(nextVal, IDVal, DirKind, IDLoc);
  case DK_BYTE:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    [[fallthrough]];
  case DK_SBYTE:
  case DK_DB:
    Lex();
    return parseDirectiveNamedValue(nextVal, 1, IDVal, IDLoc);
  case DK_WORD:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    [[fallthrough]];
  case DK_SWORD:
  case DK_DW:
    Lex();
    return parseDirectiveNamedValue(nextVal, 2, IDVal, IDLoc);
  case DK_DWORD:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    [[fallthrough]];
  case DK_SDWORD:
  case DK_DD:
    Lex();
    return parseDirectiveNamedValue(nextVal, 4, IDVal, IDLoc);
  case DK_FWORD:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    [[fallthrough]];
  case DK_DF:
    Lex();
    return parseDirectiveNamedValue(nextVal, 6, IDVal, IDLoc);
  case DK_QWORD:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    [[fallthrough]];
  case DK_SQWORD:
  case DK_DQ:
    Lex();
    return parseDirectiveNamedValue(nextVal, 8, IDVal, IDLoc);
  case DK_REAL4:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    Lex();
    return parseDirectiveNamedRealValue(nextVal, APFloat::IEEEsingle(), 4,
                                        IDVal, IDLoc);
  case DK_REAL8:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    Lex();
    return parseDirectiveNamedRealValue(nextVal, APFloat::IEEEdouble(), 8,
                                        IDVal, IDLoc);
  case DK_REAL10:
    if (afterNextTok.is(AsmToken::Identifier) &&
        afterNextTok.getString().equals_insensitive("ptr")) {
      // Size directive; part of an instruction.
      break;
    }
    Lex();
    return parseDirectiveNamedRealValue(nextVal, APFloat::x87DoubleExtended(),
                                        10, IDVal, IDLoc);
  case DK_STRUCT:
  case DK_UNION:
    Lex();
    return parseDirectiveStruct(nextVal, DirKind, IDVal, IDLoc);
  case DK_ENDS:
    Lex();
    return parseDirectiveEnds(IDVal, IDLoc);
  case DK_MACRO: {
    // (The first parameter name is the next token.)
    const SaveAndRestore InHeader(InMacroHeader, true);
    PreprocessedLine = nullptr;
    Lex();
    return parseDirectiveMacro(IDVal, IDLoc);
  }
  }

  // Finally, we check if this is allocating a variable with user-defined type,
  // and not an instruction with a '<type> PTR' operand.
  const bool IsCast = afterNextTok.is(AsmToken::Identifier) &&
                      afterNextTok.getString().equals_insensitive("ptr");
  auto NextIt = Structs.find(nextVal.lower());
  // ML.EXE: a structure only the first pass knows makes no data here (A2008).
  if (nextTok.is(AsmToken::Identifier) && !IsCast && NextIt == Structs.end()) {
    const SaveAndRestore OwnOnly(IgnoreFirstPass, true);
    if (FirstPass && !findStruct(nextVal.lower()) &&
        FirstPass->findStruct(nextVal.lower())) {
      const AsmToken After = peekTok();
      eatToEndOfStatement();
      const bool AfterType =
          (After.is(AsmToken::Identifier) || After.is(AsmToken::Question)) &&
          (After.is(AsmToken::Question) || After.getString() == "?" ||
           isRegisterName(After.getString()) ||
           StringSwitch<bool>(After.getString().lower())
               .Cases({"ptr", "near", "far", "offset"}, true)
               .Default(false));
      return Error(AfterType ? nextLoc : IDLoc,
                   "A2008:syntax error : " +
                       (AfterType ? nextVal.str() : IDVal.str()));
    }
  }
  if (NextIt != Structs.end() && !IsCast) {
    Lex();
    return parseDirectiveNamedStructValue(/*Structure=*/NextIt->getValue(),
                                          nextVal, nextLoc, IDVal);
  }
  if (nextTok.is(AsmToken::Identifier) && !IsCast &&
      (findDataType(nextVal, UserType) || FindWideType(nextVal, UserType))) {
    Lex();
    return parseTypedData(UserType, nextVal, IDVal, IDLoc);
  }

  // ML.EXE: ASSUME and INVOKE (ML64.EXE has neither).
  if (!is64Bit() && StructInProgress.empty() &&
      IDVal.equals_insensitive("assume"))
    return parseDirectiveAssume();
  if (!is64Bit() && StructInProgress.empty() &&
      IDVal.equals_insensitive("invoke")) {
    if (checkForValidSection())
      return true;
    return parseDirectiveInvoke(IDLoc);
  }

  // There is no code in a structure: this is a field of an unknown type.
  if (!StructInProgress.empty()) {
    // (ML.EXE names the type before '?', and PTR, else the field.)
    if (nextTok.is(AsmToken::Identifier))
      return peekTok().is(AsmToken::Question) || peekTok().getString() == "?" ||
                     nextVal.equals_insensitive("ptr")
                 ? Error(nextLoc, "A2008:syntax error : " + nextVal)
                 : Error(IDLoc, "A2008:syntax error : " + IDVal);
    return Error(IDLoc,
                 "expected a field in '" + StructInProgress.back().Name + "'");
  }

  // __asm _emit or __asm __emit
  if (ParsingMSInlineAsm && (IDVal == "_emit" || IDVal == "__emit" ||
                             IDVal == "_EMIT" || IDVal == "__EMIT"))
    return parseDirectiveMSEmit(IDLoc, Info, IDVal.size());

  // __asm align
  if (ParsingMSInlineAsm && (IDVal == "align" || IDVal == "ALIGN"))
    return parseDirectiveMSAlign(IDLoc, Info);

  if (ParsingMSInlineAsm && (IDVal == "even" || IDVal == "EVEN"))
    Info.AsmRewrites->emplace_back(AOK_EVEN, IDLoc, 4);
  if (checkForValidSection() || emitPrologue(IDLoc))
    return true;

  // Canonicalize the opcode to lower case.
  std::string OpcodeStr = IDVal.lower();
  bool IsReturn;
  if (parseReturn(OpcodeStr, IDLoc, IsReturn))
    return true;
  if (IsReturn)
    return false;
  IsSecondPassStatement = true;
  const SaveAndRestore Instruction(CurrentInstruction, ++NumInstructions);
  InstructionRefs.clear();
  ParseInstructionInfo IInfo(Info.AsmRewrites);
  bool ParseHadError = getTargetParser().parseInstruction(IInfo, OpcodeStr, ID,
                                                          Info.ParsedOperands);
  Info.ParseError = ParseHadError;

  // Dump the parsed representation, if requested.
  if (getShowParsedOperands()) {
    SmallString<256> Str;
    raw_svector_ostream OS(Str);
    OS << "parsed instruction: [";
    for (unsigned i = 0; i != Info.ParsedOperands.size(); ++i) {
      if (i != 0)
        OS << ", ";
      Info.ParsedOperands[i]->print(OS, MAI);
    }
    OS << "]";

    printMessage(IDLoc, SourceMgr::DK_Note, OS.str());
  }

  // Fail even if ParseInstruction erroneously returns false.
  if (hasPendingError() || ParseHadError) {
    holdOperandErrors();
    return true;
  }

  // If parsing succeeded, match the instruction.
  if (!ParseHadError) {
    emitDebugLine(IDLoc);
    uint64_t ErrorInfo;
    if (getTargetParser().matchAndEmitInstruction(
            IDLoc, Info.Opcode, Info.ParsedOperands, Out, ErrorInfo,
            getTargetParser().isParsingMSInlineAsm())) {
      holdOperandErrors();
      return true;
    }
  }
  return false;
}

// Parse and erase curly braces marking block start/end.
bool MasmParser::parseCurlyBlockScope(
    SmallVectorImpl<AsmRewrite> &AsmStrRewrites) {
  // Identify curly brace marking block start/end.
  if (Lexer.isNot(AsmToken::LCurly) && Lexer.isNot(AsmToken::RCurly))
    return false;

  SMLoc StartLoc = Lexer.getLoc();
  Lex(); // Eat the brace.
  if (Lexer.is(AsmToken::EndOfStatement))
    Lex(); // Eat EndOfStatement following the brace.

  // Erase the block start/end brace from the output asm string.
  AsmStrRewrites.emplace_back(AOK_Skip, StartLoc, Lexer.getLoc().getPointer() -
                                                  StartLoc.getPointer());
  return true;
}

/// parseCppHashLineFilenameComment as this:
///   ::= # number "filename"
bool MasmParser::parseCppHashLineFilenameComment(SMLoc L) {
  Lex(); // Eat the hash token.
  // Lexer only ever emits HashDirective if it fully formed if it's
  // done the checking already so this is an internal error.
  assert(getTok().is(AsmToken::Integer) &&
         "Lexing Cpp line comment: Expected Integer");
  int64_t LineNumber = getTok().getIntVal();
  Lex();
  assert(getTok().is(AsmToken::String) &&
         "Lexing Cpp line comment: Expected String");
  StringRef Filename = getTok().getString();
  Lex();

  // Get rid of the enclosing quotes.
  Filename = Filename.substr(1, Filename.size() - 2);

  // Save the SMLoc, Filename and LineNumber for later use by diagnostics
  // and possibly DWARF file info.
  CppHashInfo.Loc = L;
  CppHashInfo.Filename = Filename;
  CppHashInfo.LineNumber = LineNumber;
  CppHashInfo.Buf = CurBuffer;
  if (FirstCppHashFilename.empty())
    FirstCppHashFilename = Filename;
  return false;
}

/// will use the last parsed cpp hash line filename comment
/// for the Filename and LineNo if any in the diagnostic.
void MasmParser::DiagHandler(const SMDiagnostic &OrigDiag, void *Context) {
  const MasmParser *Parser = static_cast<const MasmParser *>(Context);
  raw_ostream &OS = errs();
  // ML.EXE's number and text, also for what the context reports.
  SMDiagnostic Translated;
  const SMDiagnostic *DiagP = &OrigDiag;
  if (OrigDiag.getKind() == SourceMgr::DK_Error && OrigDiag.getSourceMgr() &&
      OrigDiag.getLoc().isValid()) {
    const SourceMgr &SM = *OrigDiag.getSourceMgr();
    const char *Begin = nullptr;
    if (unsigned Buf = SM.FindBufferContainingLoc(OrigDiag.getLoc()))
      Begin = SM.getMemoryBuffer(Buf)->getBufferStart();
    std::string Text =
        getMasmErrorText(OrigDiag.getMessage(), Parser->is64Bit(),
                         OrigDiag.getLoc().getPointer(), Begin);
    if (Text != OrigDiag.getMessage()) {
      Translated = SMDiagnostic(SM, OrigDiag.getLoc(), OrigDiag.getFilename(),
                                OrigDiag.getLineNo(), OrigDiag.getColumnNo(),
                                OrigDiag.getKind(), Text,
                                OrigDiag.getLineContents(),
                                OrigDiag.getRanges());
      DiagP = &Translated;
    }
  }
  const SMDiagnostic &Diag = *DiagP;

  const SourceMgr &DiagSrcMgr = *Diag.getSourceMgr();
  SMLoc DiagLoc = Diag.getLoc();
  unsigned DiagBuf = DiagSrcMgr.FindBufferContainingLoc(DiagLoc);
  unsigned CppHashBuf =
      Parser->SrcMgr.FindBufferContainingLoc(Parser->CppHashInfo.Loc);

  // Like SourceMgr::printMessage() we need to print the include stack if any
  // before printing the message.
  unsigned DiagCurBuffer = DiagSrcMgr.FindBufferContainingLoc(DiagLoc);
  if (!Parser->SavedDiagHandler && DiagCurBuffer &&
      DiagCurBuffer != DiagSrcMgr.getMainFileID()) {
    SMLoc ParentIncludeLoc = DiagSrcMgr.getParentIncludeLoc(DiagCurBuffer);
    DiagSrcMgr.PrintIncludeStack(ParentIncludeLoc, OS);
  }

  // If we have not parsed a cpp hash line filename comment or the source
  // manager changed or buffer changed (like in a nested include) then just
  // print the normal diagnostic using its Filename and LineNo.
  if (!Parser->CppHashInfo.LineNumber || &DiagSrcMgr != &Parser->SrcMgr ||
      DiagBuf != CppHashBuf) {
    if (Parser->SavedDiagHandler)
      Parser->SavedDiagHandler(Diag, Parser->SavedDiagContext);
    else
      Diag.print(nullptr, OS);
    return;
  }

  // Use the CppHashFilename and calculate a line number based on the
  // CppHashInfo.Loc and CppHashInfo.LineNumber relative to this Diag's SMLoc
  // for the diagnostic.
  const std::string &Filename = std::string(Parser->CppHashInfo.Filename);

  int DiagLocLineNo = DiagSrcMgr.FindLineNumber(DiagLoc, DiagBuf);
  int CppHashLocLineNo =
      Parser->SrcMgr.FindLineNumber(Parser->CppHashInfo.Loc, CppHashBuf);
  int LineNo =
      Parser->CppHashInfo.LineNumber - 1 + (DiagLocLineNo - CppHashLocLineNo);

  SMDiagnostic NewDiag(*Diag.getSourceMgr(), Diag.getLoc(), Filename, LineNo,
                       Diag.getColumnNo(), Diag.getKind(), Diag.getMessage(),
                       Diag.getLineContents(), Diag.getRanges());

  if (Parser->SavedDiagHandler)
    Parser->SavedDiagHandler(NewDiag, Parser->SavedDiagContext);
  else
    NewDiag.print(nullptr, OS);
}

// This is similar to the IsIdentifierChar function in AsmLexer.cpp, but does
// not accept '.'.
static bool isMacroParameterChar(char C) {
  return isAlnum(C) || C == '_' || C == '$' || C == '@' || C == '?';
}

bool MasmParser::expandMacro(raw_svector_ostream &OS, StringRef Body,
                             ArrayRef<MCAsmMacroParameter> Parameters,
                             ArrayRef<MCAsmMacroArgument> A,
                             const std::vector<std::string> &Locals, SMLoc L) {
  unsigned NParameters = Parameters.size();
  if (NParameters != A.size())
    return Error(L, "Wrong number of arguments");
  StringMap<std::string> LocalSymbols;
  std::string Name;
  Name.reserve(6);
  for (StringRef Local : Locals) {
    raw_string_ostream LocalName(Name);
    LocalName << "??"
              << format_hex_no_prefix(LocalCounter++, 4, /*Upper=*/true);
    LocalSymbols.insert({Local, Name});
    Name.clear();
  }

  std::optional<char> CurrentQuote;
  while (!Body.empty()) {
    // Scan for the next substitution.
    std::size_t End = Body.size(), Pos = 0;
    std::size_t IdentifierPos = End;
    for (; Pos != End; ++Pos) {
      // Find the next possible macro parameter, including preceding a '&'
      // inside quotes.
      if (Body[Pos] == '&')
        break;
      if (isMacroParameterChar(Body[Pos])) {
        if (!CurrentQuote)
          break;
        if (IdentifierPos == End)
          IdentifierPos = Pos;
      } else {
        IdentifierPos = End;
      }

      // Track quotation status
      if (!CurrentQuote) {
        if (Body[Pos] == '\'' || Body[Pos] == '"')
          CurrentQuote = Body[Pos];
      } else if (Body[Pos] == CurrentQuote) {
        if (Pos + 1 != End && Body[Pos + 1] == CurrentQuote) {
          // Escaped quote, and quotes aren't identifier chars; skip
          ++Pos;
          continue;
        } else {
          CurrentQuote.reset();
        }
      }
    }
    if (IdentifierPos != End) {
      // We've recognized an identifier before an apostrophe inside quotes;
      // check once to see if we can expand it.
      Pos = IdentifierPos;
      IdentifierPos = End;
    }

    // Add the prefix.
    OS << Body.slice(0, Pos);

    // Check if we reached the end.
    if (Pos == End)
      break;

    unsigned I = Pos;
    bool InitialAmpersand = (Body[I] == '&');
    if (InitialAmpersand) {
      ++I;
      ++Pos;
    }
    while (I < End && isMacroParameterChar(Body[I]))
      ++I;

    const char *Begin = Body.data() + Pos;
    StringRef Argument(Begin, I - Pos);
    const std::string ArgumentLower = Argument.lower();
    unsigned Index = 0;

    for (; Index < NParameters; ++Index)
      if (Parameters[Index].Name.equals_insensitive(ArgumentLower))
        break;

    if (Index == NParameters) {
      if (InitialAmpersand)
        OS << '&';
      auto it = LocalSymbols.find(ArgumentLower);
      if (it != LocalSymbols.end())
        OS << it->second;
      else
        OS << Argument;
      Pos = I;
    } else {
      for (const AsmToken &Token : A[Index])
        OS << Token.getString();

      Pos += Argument.size();
      if (Pos < End && Body[Pos] == '&') {
        ++Pos;
      }
    }
    // Update the scan point.
    Body = Body.substr(Pos);
  }

  return false;
}

/// The text of the argument %Expr of a macro. ML64.EXE writes a negative
/// number, or the low 32 bits; in the default radix.
std::string MasmParser::getNumberText(const MCExpr *Expr, int64_t Value) {
  const auto *CE = dyn_cast<MCConstantExpr>(Expr);
  if (!CE || !CE->isNegative())
    Value = uint32_t(Value);
  return toString(APInt(64, Value, /*isSigned=*/true),
                  getLexer().getMasmDefaultRadix(), /*Signed=*/true);
}

/// The macro function \p Name.
bool MasmParser::isMacroFunction(StringRef Name) {
  const MCAsmMacro *M = getContext().lookupMacro(Name.lower());
  return (M && M->IsFunction) || BuiltinFunctionMap.count(Name.lower());
}

/// Evaluate the macro function at \p Pos in the current buffer, the name of
/// which has \p Length characters, and move \p Pos behind it.
bool MasmParser::evaluateFunctionAt(const char *&Pos, size_t Length,
                                    std::string &Value) {
  const SMLoc Loc = SMLoc::getFromPointer(Pos);
  const StringRef Name(Pos, Length);
  const unsigned Buffer = CurBuffer;
  SMLoc EndLoc;
  jumpToLoc(SMLoc::getFromPointer(Pos + Length), CurBuffer,
            EndStatementAtEOFStack.back());
  Lex(DoNotExpandMacros); // '('
  const MCAsmMacro *M = getContext().lookupMacro(Name.lower());
  Value.clear();
  if (M && M->IsFunction
          ? evaluateMacroFunction(M, Loc, Value, EndLoc)
          : evaluateBuiltinMacroFunction(
                BuiltinFunctionMap.lookup(Name.lower()), Name, Value, EndLoc))
    return true;
  if (CurBuffer != Buffer)
    return Error(Loc, "unterminated macro function");
  Pos = EndLoc.getPointer();
  return false;
}

/// Parse an argument of a macro, up to the next ',', the end of the statement,
/// or a ')' without '(' if \p EndTok is that. The current token is its first,
/// not expanded, and then the one after the argument.
///
/// As in ML64.EXE it is a text: blanks are kept, <...> loses its brackets, '!'
/// escapes a character, macro functions are expanded, text macros only after
/// '%'. '%' first evaluates an expression.
bool MasmParser::parseMacroArgument(std::string &Text,
                                    AsmToken::TokenKind EndTok) {
  Text.clear();
  const char *Pos = getTok().getLoc().getPointer();
  const char *BufferEnd = SrcMgr.getMemoryBuffer(CurBuffer)->getBufferEnd();
  auto AtEndOfLine = [&](const char *P) {
    return P == BufferEnd || *P == '\n' || *P == '\r' || *P == '\0';
  };
  auto AtEnd = [&](const char *P) {
    return AtEndOfLine(P) || *P == ';' || *P == ',' ||
           (EndTok == AsmToken::RParen && *P == ')' && !ArgumentParenLevel);
  };
  auto SkipBlanks = [&](const char *P) {
    while (P != BufferEnd && (*P == ' ' || *P == '\t'))
      ++P;
    return P;
  };
  auto IsNameChar = [](char C) {
    return isAlnum(C) || C == '_' || C == '@' || C == '$' || C == '?';
  };
  auto GetName = [&](const char *P) {
    const char *Begin = P;
    while (P != BufferEnd && IsNameChar(*P))
      ++P;
    return StringRef(Begin, P - Begin);
  };
  auto FindText = [&](StringRef Name) -> const Variable * {
    auto It = Variables.find(Name.lower());
    return It != Variables.end() && It->second.IsText ? &It->second : nullptr;
  };
  auto Resume = [&] {
    jumpToLoc(SMLoc::getFromPointer(Pos), CurBuffer,
              EndStatementAtEOFStack.back());
    Lex(DoNotExpandMacros);
    return false;
  };

  if (*Pos == '%' && Pos != BufferEnd) {
    Pos = SkipBlanks(Pos + 1);
    if (AtEnd(Pos))
      return Resume();
    const StringRef Name = GetName(Pos);
    const Variable *Var = FindText(Name);
    const char *Next = SkipBlanks(Name.end());
    const bool IsFunction = !Name.empty() && !AtEndOfLine(Next) &&
                            *Next == '(' && isMacroFunction(Name);
    if (IsFunction) {
      // (Roughly, to find out whether it is a part of an expression.)
      unsigned Depth = 0;
      do {
        Depth += *Next == '(';
        Depth -= *Next == ')';
        ++Next;
      } while (Depth && !AtEndOfLine(Next));
      Next = SkipBlanks(Next);
    }
    const bool IsOperand =
        !AtEnd(Next) &&
        (StringRef("+-*/[(.").contains(*Next) ||
         StringSwitch<bool>(GetName(Next))
             .CasesLower({"mod", "shl", "shr", "and", "or", "xor"}, true)
             .CasesLower({"eq", "ne", "lt", "le", "gt", "ge"}, true)
             .Default(false));
    if (IsOperand || (!Var && !IsFunction)) {
      jumpToLoc(SMLoc::getFromPointer(Pos), CurBuffer,
                EndStatementAtEOFStack.back());
      const SMLoc Loc = Lex().getLoc();
      const MCExpr *Expr;
      int64_t Value;
      if (parseExpression(Expr))
        return true;
      if (!Expr->evaluateAsAbsolute(Value, getStreamer().getAssemblerPtr()))
        return Error(Loc, "expected absolute expression");
      Text = getNumberText(Expr, Value);
      return false;
    }
    if (IsFunction) {
      if (evaluateFunctionAt(Pos, Name.size(), Text))
        return true;
    } else {
      Text = Var->TextValue;
      Pos = Name.end();
    }
  }

  const char *Blanks = Pos; // Those before Pos; not at the end.
  std::string Pending;      // The same, of the lines before.
  while (!AtEnd(Pos)) {
    const char C = *Pos;
    if (C == ' ' || C == '\t') {
      ++Pos;
      continue;
    }
    if (C == '\\') {
      const char *Next = SkipBlanks(Pos + 1);
      if (AtEndOfLine(Next) || *Next == ';') {
        // The argument goes on in the next line; blanks here do not count.
        Pending.append(Blanks, Pos);
        while (Next != BufferEnd && *Next != '\n')
          ++Next;
        Pos = Blanks = SkipBlanks(Next == BufferEnd ? Next : Next + 1);
        continue;
      }
    }
    if (!Text.empty()) {
      Text += Pending;
      Text.append(Blanks, Pos);
    }
    Pending.clear();

    SMLoc StartLoc = SMLoc::getFromPointer(Pos), EndLoc;
    if (C == '<') {
      if (isAngleBracketString(StartLoc, EndLoc)) {
        const char *Begin = Pos + 1;
        Pos = EndLoc.getPointer();
        Text += angleBracketString(StringRef(Begin, Pos - Begin - 1));
      } else {
        // ML64.EXE takes the rest of the line.
        for (++Pos; !AtEndOfLine(Pos); ++Pos)
          Text += *Pos;
      }
    } else if (C == '"' || C == '\'') {
      do
        Text += *Pos++;
      while (!AtEndOfLine(Pos) && *Pos != C);
      if (AtEndOfLine(Pos))
        return Error(StartLoc, "missing quotation mark in string");
      Text += *Pos++;
    } else if (C == '!' && !AtEndOfLine(Pos + 1)) {
      Text += Pos[1];
      Pos += 2;
    } else if (C == '%' && !GetName(Pos + 1).empty()) {
      const StringRef Name = GetName(Pos + 1);
      const MCSymbol *Sym = getContext().lookupSymbol(Name);
      int64_t Value;
      Pos = Name.end();
      if (const Variable *Var = FindText(Name))
        Text += Var->TextValue;
      else if (const MCExpr *Expr =
                   Sym && Sym->isVariable() ? Sym->getVariableValue() : nullptr;
               Expr && Expr->evaluateAsAbsolute(Value))
        Text += getNumberText(Expr, Value);
      else
        Text.append(Name.begin() - 1, Name.end());
    } else if (IsNameChar(C)) {
      const StringRef Name = GetName(Pos);
      const char *Next = SkipBlanks(Name.end());
      if (!AtEndOfLine(Next) && *Next == '(' && isMacroFunction(Name)) {
        std::string Value;
        if (evaluateFunctionAt(Pos, Name.size(), Value))
          return true;
        Text += Value;
      } else {
        Text += Name;
        Pos = Name.end();
      }
    } else {
      if (EndTok == AsmToken::RParen)
        ArgumentParenLevel += C == '(' ? 1 : C == ')' ? -1 : 0;
      Text += C;
      ++Pos;
    }
    Blanks = Pos;
  }
  return Resume();
}

/// Parse the arguments of a macro up to \p EndTok, which is the current token
/// then; the current token is the first one, not expanded.
bool MasmParser::parseMacroArguments(const MCAsmMacro *M,
                                     MCAsmMacroArguments &A,
                                     AsmToken::TokenKind EndTok) {
  SaveAndRestore<unsigned> ParenLevel(ArgumentParenLevel, 0);
  const size_t NParameters = M->Parameters.size();
  A.resize(NParameters);
  if (getTok().isNot(EndTok)) {
    for (size_t Index = 0;; ++Index) {
      const SMLoc Loc = getTok().getLoc();
      std::string Text;
      if (parseMacroArgument(Text, EndTok))
        return addErrorSuffix(" in '" + M->Name + "' macro");
      if (Index < NParameters && M->Parameters[Index].Vararg) {
        // The rest, without the blanks around the commas.
        while (getTok().is(AsmToken::Comma)) {
          Lex(DoNotExpandMacros);
          std::string Next;
          if (parseMacroArgument(Next, EndTok))
            return addErrorSuffix(" in '" + M->Name + "' macro");
          Text += ',';
          Text += Next;
        }
      }
      // An empty argument is like none.
      if (Index < NParameters && !Text.empty())
        A[Index].emplace_back(AsmToken::String,
                              getContext().allocateString(Text));
      if (Index == NParameters &&
          Warning(Loc, "too many arguments for macro '" + M->Name +
                           "'; the rest is not used"))
        return true;
      if (getTok().isNot(AsmToken::Comma))
        break;
      Lex(DoNotExpandMacros);
    }
    if (getTok().isNot(EndTok))
      return TokError("unexpected token in the arguments of macro '" + M->Name +
                      "'");
  }

  bool Failure = false;
  for (size_t Index = 0; Index != NParameters; ++Index) {
    if (!A[Index].empty())
      continue;
    const MCAsmMacroParameter &Parameter = M->Parameters[Index];
    if (Parameter.Required)
      Failure |= Error(getTok().getLoc(),
                       "missing value for required parameter '" +
                           Parameter.Name + "' in macro '" + M->Name + "'");
    A[Index] = Parameter.Value;
  }
  return Failure;
}

bool MasmParser::handleMacroEntry(const MCAsmMacro *M, SMLoc NameLoc,
                                  AsmToken::TokenKind ArgumentEndTok) {
  // Arbitrarily limit macro nesting depth (default matches 'as'). We can
  // eliminate this, although we should protect against infinite loops.
  unsigned MaxNestingDepth = AsmMacroMaxNestingDepth;
  if (ActiveMacros.size() == MaxNestingDepth) {
    std::ostringstream MaxNestingDepthError;
    MaxNestingDepthError << "macros cannot be nested more than "
                         << MaxNestingDepth << " levels deep."
                         << " Use -asm-macro-max-nesting-depth to increase "
                            "this limit.";
    return TokError(MaxNestingDepthError.str());
  }

  MCAsmMacroArguments A;
  // (An argument can purge the macro, or define it anew.)
  const MCAsmMacro Copy = *M;
  M = &Copy;
  if (parseMacroArguments(M, A, ArgumentEndTok))
    return true;
  const bool IsFunction = ArgumentEndTok == AsmToken::RParen;
  const SMLoc EndLoc = getTok().getEndLoc();
  if (!IsFunction && parseToken(ArgumentEndTok))
    return true;

  // Macro instantiation is lexical, unfortunately. We construct a new buffer
  // to hold the macro body with substitutions.
  SmallString<256> Buf;
  StringRef Body = M->Body;
  raw_svector_ostream OS(Buf);

  if (expandMacro(OS, Body, M->Parameters, A, M->Locals, getTok().getLoc()))
    return true;

  // We include the endm in the buffer as our cue to exit the macro
  // instantiation.
  OS << "endm\n";

  std::unique_ptr<MemoryBuffer> Instantiation =
      MemoryBuffer::getMemBufferCopy(OS.str(), "<instantiation>");

  // Create the macro instantiation object and add to the current macro
  // instantiation stack.
  MacroInstantiation *MI =
      new MacroInstantiation{NameLoc,
                             CurBuffer,
                             IsFunction ? EndLoc : getTok().getLoc(),
                             TheCondStack.size(),
                             NameLoc,
                             IsFunction};
  ActiveMacros.push_back(MI);

  ++NumOfMacroInstantiations;

  // Jump to the macro instantiation and prime the lexer.
  CurBuffer = SrcMgr.AddNewSourceBuffer(std::move(Instantiation), SMLoc());
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer());
  EndStatementAtEOFStack.push_back(true);
  Lex();

  return false;
}

void MasmParser::handleMacroExit() {
  // Jump to the token we should return to, and consume it.
  EndStatementAtEOFStack.pop_back();
  jumpToLoc(ActiveMacros.back()->ExitLoc, ActiveMacros.back()->ExitBuffer,
            EndStatementAtEOFStack.back());
  // The caller of a function knows whether to expand what follows.
  Lex(ActiveMacros.back()->IsFunction ? DoNotExpandMacros : ExpandMacros);

  // Pop the instantiation entry.
  delete ActiveMacros.back();
  ActiveMacros.pop_back();
}

/// Run the macro function \p M; '(' is the current token, and then the one
/// after the matching ')', which ends at \p EndLoc; that one is not expanded.
bool MasmParser::evaluateMacroFunction(const MCAsmMacro *M, SMLoc NameLoc,
                                       std::string &ExitValue, SMLoc &EndLoc) {
  if (!M->IsFunction)
    return Error(NameLoc, "cannot invoke macro procedure as function");

  if (getTok().isNot(AsmToken::LParen))
    return TokError("invoking macro function '" + M->Name +
                    "' requires arguments in parentheses");
  Lex(DoNotExpandMacros);
  if (handleMacroEntry(M, NameLoc, AsmToken::RParen))
    return true;
  EndLoc = ActiveMacros.back()->ExitLoc;

  // (/EP writes the statements of the macro before the one with its value.)
  const char *const SourceLine = std::exchange(PreprocessedLine, nullptr);
  const char *const SourceEnd = std::exchange(PreprocessedEnd, nullptr);
  const char *const StatementLine = LastStatementLine;
  llvm::scope_exit RestoreLine([&] {
    if (writesPreprocessed())
      writePreprocessedLine();
    PreprocessedLine = SourceLine;
    PreprocessedEnd = SourceEnd;
    LastStatementLine = StatementLine;
  });

  // Parse all statements in the macro, retrieving the exit value when it ends.
  SmallVector<AsmRewrite, 4> AsmStrRewrites;
  while (Lexer.isNot(AsmToken::Eof)) {
    ParseStatementInfo Info(&AsmStrRewrites);
    bool HasError = parseStatement(Info, nullptr);

    if (!HasError && Info.ExitValue) {
      ExitValue = std::move(*Info.ExitValue);
      break;
    }

    // If we have a Lexer Error we are on an Error Token. Load in Lexer Error
    // for printing ErrMsg via Lex() only if no (presumably better) parser error
    // exists.
    if (HasError && !hasPendingError() && Lexer.getTok().is(AsmToken::Error))
      Lex();

    // parseStatement returned true so may need to emit an error.
    printPendingErrors();

    // Skipping to the next line if needed.
    if (HasError && !getLexer().justConsumedEOL())
      eatToEndOfStatement();
  }

  return false;
}

bool MasmParser::handleMacroInvocation(const MCAsmMacro *M, SMLoc NameLoc) {
  std::string ExitValue;
  SMLoc EndLoc;
  if (evaluateMacroFunction(M, NameLoc, ExitValue, EndLoc))
    return true;
  // Exit values may require lexing, unfortunately.
  expandText(ExitValue, Lexer.getLoc(), {NameLoc, EndLoc});
  return false;
}

/// parseIdentifier:
///   ::= identifier
///   ::= string
bool MasmParser::parseIdentifier(StringRef &Res,
                                 IdentifierPositionKind Position) {
  // The assembler has relaxed rules for accepting identifiers, in particular we
  // allow things like '.globl $foo' and '.def @feat.00', which would normally
  // be separate tokens. At this level, we have already lexed so we cannot
  // (currently) handle this as a context dependent token, instead we detect
  // adjacent tokens and return the combined identifier.
  if (Lexer.is(AsmToken::Dollar) || Lexer.is(AsmToken::At)) {
    SMLoc PrefixLoc = getLexer().getLoc();

    // Consume the prefix character, and check for a following identifier.

    AsmToken nextTok = peekTok(false);

    if (nextTok.isNot(AsmToken::Identifier))
      return true;

    // We have a '$' or '@' followed by an identifier, make sure they are adjacent.
    if (PrefixLoc.getPointer() + 1 != nextTok.getLoc().getPointer())
      return true;

    // eat $ or @
    Lexer.Lex(); // Lexer's Lex guarantees consecutive token.
    // Construct the joined identifier and consume the token.
    Res =
        StringRef(PrefixLoc.getPointer(), getTok().getIdentifier().size() + 1);
    Lex(); // Parser Lex to maintain invariants.
    return false;
  }

  if (Lexer.isNot(AsmToken::Identifier) && Lexer.isNot(AsmToken::String))
    return true;

  Res = getTok().getIdentifier();

  // Consume the identifier token - but if parsing certain directives, avoid
  // lexical expansion of the next token.
  ExpandKind ExpandNextToken = ExpandMacros;
  if (Position == StartOfStatement &&
      StringSwitch<bool>(Res)
          .CaseLower("echo", true)
          .CasesLower({"ifdef", "ifndef", "elseifdef", "elseifndef"}, true)
          // Text items: parseTextItem expands a text macro name itself.
          .CasesLower({"ifidn", "ifidni", "ifdif", "ifdifi"}, true)
          .CasesLower({"elseifidn", "elseifidni", "elseifdif", "elseifdifi"},
                      true)
          .CasesLower({".erridn", ".erridni", ".errdif", ".errdifi"}, true)
          .CasesLower({"ifb", "ifnb", "elseifb", "elseifnb"}, true)
          .CasesLower({".errb", ".errnb", "exitm"}, true)
          .Default(getContext().lookupMacro(Res.lower()))) {
    ExpandNextToken = DoNotExpandMacros;
  }
  Lex(ExpandNextToken);

  return false;
}

/// parseDirectiveEquate:
///  ::= name "=" expression
///    | name "equ" expression    (not redefinable)
///    | name "equ" text-list
///    | name "textequ" text-list (redefinability unspecified)
bool MasmParser::parseDirectiveEquate(StringRef IDVal, StringRef Name,
                                      DirectiveKind DirKind, SMLoc NameLoc) {
  auto BuiltinIt = BuiltinSymbolMap.find(Name.lower());
  if (BuiltinIt != BuiltinSymbolMap.end())
    return Error(NameLoc, "cannot redefine a built-in symbol");
  if (checkSymbolName(Name, NameLoc))
    return true;

  if (DirKind == DK_TEXTEQU) {
    std::string Value;
    return parseTextList(Value)
               ? addErrorSuffix(" in '" + Twine(IDVal) + "' directive")
               : setTextEquate(Name, NameLoc, Value);
  }

  SMLoc StartLoc = Lexer.getLoc();
  if (DirKind == DK_EQU) {
    std::string Value;
    if (!parseTextItem(Value)) {
      // Accept a text-list, not just one text-item.
      if (getTok().is(AsmToken::Comma)) {
        Lex(DoNotExpandMacros);
        std::string Rest;
        if (parseTextList(Rest))
          return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
        Value += Rest;
      }
      return setTextEquate(Name, NameLoc, Value);
    }
  }

  // Parse as expression assignment.
  Variable &Var = Variables[Name.lower()];
  if (Var.Name.empty())
    Var.Name = Name;
  const MCExpr *Expr;
  SMLoc EndLoc;
  if (DirKind == DK_EQU && isWideLiteral()) {
    // Too large for a number, so it is a text (ML64.EXE: none of more than 64
    // bits).
    // (It is defined all the same.)
    if (is64Bit())
      printError(getTok().getLoc(), "A2084:constant value too large");
    APInt Number;
    bool Negative;
    if (parseWideLiteral(Expr, Number, Negative))
      return true;
    EndLoc = getTok().getLoc();
    Expr =
        MCSymbolRefExpr::create(getContext().createTempSymbol(), getContext());
  } else if (DirKind == DK_EQU &&
             (getTok().is(AsmToken::Real) ||
              ((getTok().is(AsmToken::Minus) || getTok().is(AsmToken::Plus)) &&
               peekTok().is(AsmToken::Real)))) {
    // A real number is a text, as its size is not known here.
    while (getTok().isNot(AsmToken::EndOfStatement)) {
      EndLoc = getTok().getEndLoc();
      Lex();
    }
    Expr =
        MCSymbolRefExpr::create(getContext().createTempSymbol(), getContext());
  } else if (parseExpression(Expr, EndLoc)) {
    if (DirKind != DK_EQU)
      return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
    // ML.EXE: X EQU 1 / 0 is a text; the error comes where it is used.
    clearPendingErrors();
    EndLoc = StartLoc;
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof)) {
      EndLoc = getTok().getEndLoc();
      Lex();
    }
    if (SrcMgr.FindBufferContainingLoc(EndLoc) !=
            SrcMgr.FindBufferContainingLoc(StartLoc) ||
        EndLoc.getPointer() < StartLoc.getPointer())
      EndLoc = StartLoc;
    return setTextEquate(
        Name, NameLoc,
        StringRef(StartLoc.getPointer(),
                  EndLoc.getPointer() - StartLoc.getPointer()));
  }
  StringRef ExprAsString = StringRef(
      StartLoc.getPointer(), EndLoc.getPointer() - StartLoc.getPointer());

  int64_t Value;
  if (!Expr->evaluateAsAbsolute(Value, getStreamer().getAssemblerPtr())) {
    // ML.EXE: a register that is added, subtracted or scaled is an address.
    std::function<bool(const MCExpr *)> IsAddress = [&](const MCExpr *E) {
      const auto *BE = dyn_cast<MCBinaryExpr>(E);
      if (!BE)
        return false;
      if (BE->getOpcode() == MCBinaryExpr::Add ||
          BE->getOpcode() == MCBinaryExpr::Sub ||
          BE->getOpcode() == MCBinaryExpr::Mul)
        if (isa<MCTargetExpr>(BE->getLHS()) || isa<MCTargetExpr>(BE->getRHS()))
          return true;
      return IsAddress(BE->getLHS()) || IsAddress(BE->getRHS());
    };
    if (DirKind == DK_ASSIGN && IsAddress(Expr))
      return Error(StartLoc, "A2032:invalid use of register");
    if (DirKind == DK_ASSIGN) {
      // ML.EXE also accepts a relocatable expression ('alias = label'): the
      // name becomes a symbol at that address (an alias, public if declared
      // so).
      MCValue Reloc;
      MCSymbol *Sym = getContext().parseSymbol(Var.Name);
      // (Not a constant of EXTERN.)
      if (Expr->evaluateAsRelocatable(Reloc, nullptr) && Reloc.getAddSym() &&
          (isMasmExternalConstant(Reloc.getAddSym()->getName()) ||
           isMasmExternalConstant(
               Reloc.getAddSym()->getName().drop_front(!is64Bit()))))
        return Error(StartLoc, "A2026:constant expected");
      if (!Expr->evaluateAsRelocatable(Reloc, nullptr) || !Reloc.getAddSym() ||
          Reloc.getSubSym() || Reloc.getSpecifier() || Var.IsText ||
          (Sym->isDefined() && !Sym->isVariable()))
        return Error(
            StartLoc,
            "expected absolute expression; not all symbols have known values",
            {StartLoc, EndLoc});
      Var.TextValue.clear();
      Var.Redefinable = Variable::REDEFINABLE;
      Out.emitAssignment(Sym, Expr);
      return false;
    }

    // Not an absolute expression; define as a text replacement.
    return setTextEquate(Name, NameLoc, ExprAsString);
  }
  if (!isa<MCConstantExpr>(Expr))
    Expr = MCConstantExpr::create(Value, getContext());
  // (The 32-bit ML.EXE keeps all 64 bits: X = 1 SHL 32 is fine, DD X is not,
  // PUSH X takes the low 32 bits. Without the size that an operator has given
  // it.)
  MasmConstant Constant = MasmConstant::get(*cast<MCConstantExpr>(Expr));
  if (Constant.SizeInBytes != MasmConstant::Distance)
    Constant.SizeInBytes = 0;
  Constant.Weak = false;
  Expr = Constant.createExpr(getContext());

  return setNumericEquate(Name, NameLoc, Expr, DirKind == DK_ASSIGN);
}

/// Define \p Name as a text.
bool MasmParser::setTextEquate(StringRef Name, SMLoc NameLoc, StringRef Value) {
  Variable &Var = Variables[Name.lower()];
  if (Var.Name.empty())
    Var.Name = Name;
  if (!Var.IsText || Var.TextValue != Value) {
    switch (Var.Redefinable) {
    case Variable::NOT_REDEFINABLE:
      return Error(getTok().getLoc(), "invalid variable redefinition");
    case Variable::WARN_ON_REDEFINITION:
      if (Warning(NameLoc, "redefining '" + Name +
                               "', already defined on the command line")) {
        return true;
      }
      break;
    default:
      break;
    }
  }

  Var.IsText = true;
  Var.TextValue = Value.str();
  Var.Redefinable = Variable::REDEFINABLE;
  return false;
}

/// Define \p Name as the number \p Expr, which is a constant.
bool MasmParser::setNumericEquate(StringRef Name, SMLoc NameLoc,
                                  const MCExpr *Expr, bool IsRedefinable) {
  Variable &Var = Variables[Name.lower()];
  if (Var.Name.empty())
    Var.Name = Name;
  const int64_t Value = cast<MCConstantExpr>(Expr)->getValue();
  auto *Sym = static_cast<MCSymbolCOFF *>(getContext().parseSymbol(Var.Name));
  const MCConstantExpr *PrevValue =
      Sym->isVariable()
          ? dyn_cast_or_null<MCConstantExpr>(Sym->getVariableValue())
          : nullptr;
  if (Var.IsText || !PrevValue || PrevValue->getValue() != Value) {
    switch (Var.Redefinable) {
    case Variable::NOT_REDEFINABLE:
      return Error(getTok().getLoc(), "invalid variable redefinition");
    case Variable::WARN_ON_REDEFINITION:
      if (Warning(NameLoc, "redefining '" + Name +
                               "', already defined on the command line")) {
        return true;
      }
      break;
    default:
      break;
    }
  }

  Var.IsText = false;
  Var.TextValue.clear();
  Var.Redefinable =
      IsRedefinable ? Variable::REDEFINABLE : Variable::NOT_REDEFINABLE;

  Sym->setRedefinable(Var.Redefinable != Variable::NOT_REDEFINABLE);
  Sym->setVariableValue(Expr);
  Sym->setExternal(false);
  // An absolute symbol if it is public.
  if (PublicSymbols.count(Sym))
    getStreamer().emitSymbolAttribute(Sym, MCSA_Global);

  return false;
}

/// The \p Length characters of \p Text from \p Start on, the first of which
/// is 1.
bool MasmParser::cutText(std::string &Text, std::optional<int64_t> Start,
                         std::optional<int64_t> Length, SMLoc Loc) {
  const int64_t Size = Text.size();
  if (Start == 0)
    Start = 1; // As ML64.EXE.
  if (!Start || *Start < 1 || *Start > Size ||
      (Length && (*Length < 0 || *Length > Size - *Start + 1)))
    return Error(Loc, "position or length is not in the text");
  Text = Text.substr(*Start - 1, Length.value_or(Size));
  return false;
}

/// parseDirectiveTextFunction
///  ::= name "substr" textitem, start [, length]
///    | name "sizestr" textitem
///    | name "instr" [start,] textitem, textitem
bool MasmParser::parseDirectiveTextFunction(StringRef IDVal, StringRef Name,
                                            DirectiveKind DirKind,
                                            SMLoc NameLoc) {
  const SMLoc Loc = getTok().getLoc();
  if (checkSymbolName(Name, NameLoc))
    return true;
  int64_t Start = 1;
  if (DirKind == DK_INSTR) {
    // A number is not a text item, so there is no ambiguity.
    const AsmToken Tok = getTok();
    const bool IsText =
        Tok.is(AsmToken::Less) || Tok.is(AsmToken::LessLess) ||
        Tok.is(AsmToken::LessEqual) || Tok.is(AsmToken::LessGreater) ||
        Tok.is(AsmToken::Percent) ||
        (Tok.is(AsmToken::Identifier) &&
         (Variables.lookup(Tok.getIdentifier().lower()).IsText ||
          BuiltinFunctionMap.count(Tok.getIdentifier().lower())));
    if (!IsText) {
      if (parseAbsoluteExpression(Start))
        return true;
      if (getTok().isNot(AsmToken::Comma))
        return TokError("expected comma in '" + IDVal + "' directive");
      Lex(DoNotExpandMacros);
    }
  }

  std::string Text;
  if (parseTextItem(Text))
    return TokError("expected <text> in '" + IDVal + "' directive");

  int64_t Value = Text.size();
  if (DirKind == DK_SUBSTR) {
    int64_t Position;
    std::optional<int64_t> Length;
    if (parseToken(AsmToken::Comma) || parseAbsoluteExpression(Position))
      return addErrorSuffix(" in '" + IDVal + "' directive");
    if (parseOptionalToken(AsmToken::Comma) &&
        parseAbsoluteExpression(Length.emplace()))
      return true;
    return cutText(Text, Position, Length, Loc) ||
           setTextEquate(Name, NameLoc, Text);
  }
  if (DirKind == DK_INSTR) {
    std::string Pattern;
    if (getTok().isNot(AsmToken::Comma))
      return TokError("expected comma in '" + IDVal + "' directive");
    Lex(DoNotExpandMacros);
    if (parseTextItem(Pattern))
      return TokError("expected <text> in '" + IDVal + "' directive");
    if (Start < 1 || Start > int64_t(Text.size()))
      return Error(Loc, "position is not in the text");
    const size_t Found =
        Pattern.empty() ? std::string::npos : Text.find(Pattern, Start - 1);
    Value = Found == std::string::npos ? 0 : Found + 1;
  }
  return setNumericEquate(Name, NameLoc,
                          MCConstantExpr::create(Value, getContext()),
                          /*IsRedefinable=*/true);
}

bool MasmParser::parseEscapedString(std::string &Data) {
  if (check(getTok().isNot(AsmToken::String), "expected string"))
    return true;

  Data = "";
  char Quote = getTok().getString().front();
  StringRef Str = getTok().getStringContents();
  Data.reserve(Str.size());
  for (size_t i = 0, e = Str.size(); i != e; ++i) {
    Data.push_back(Str[i]);
    if (Str[i] == Quote) {
      // MASM treats doubled delimiting quotes as an escaped delimiting quote.
      // If we're escaping the string's trailing delimiter, we're definitely
      // missing a quotation mark.
      if (i + 1 == Str.size())
        return Error(getTok().getLoc(), "missing quotation mark in string");
      if (Str[i + 1] == Quote)
        ++i;
    }
  }

  Lex();
  return false;
}

bool MasmParser::parseAngleBracketString(std::string &Data) {
  SMLoc EndLoc, StartLoc = getTok().getLoc();
  if (isAngleBracketString(StartLoc, EndLoc)) {
    const char *StartChar = StartLoc.getPointer() + 1;
    const char *EndChar = EndLoc.getPointer() - 1;
    jumpToLoc(EndLoc, CurBuffer, EndStatementAtEOFStack.back());
    // Eat from '<' to '>'.
    Lex();

    Data = angleBracketString(StringRef(StartChar, EndChar - StartChar));
    return false;
  }
  return true;
}

/// Parse text items, separated by commas, up to the end of the statement. The
/// first token has not been expanded.
bool MasmParser::parseTextList(std::string &Data) {
  Data.clear();
  if (getTok().is(AsmToken::EndOfStatement))
    return false;
  while (true) {
    std::string Item;
    if (parseTextItem(Item))
      return hasPendingError() || TokError("expected <text>");
    Data += Item;
    if (getTok().isNot(AsmToken::Comma))
      return false;
    Lex(DoNotExpandMacros);
    if (getTok().is(AsmToken::EndOfStatement))
      Lex(DoNotExpandMacros); // Goes on in the next line.
  }
}

/// textItem ::= textLiteral | textMacroID | % constExpr
bool MasmParser::parseTextItem(std::string &Data) {
  switch (getTok().getKind()) {
  default:
    return true;
  case AsmToken::Percent: {
    int64_t Res;
    if (parseToken(AsmToken::Percent) || parseAbsoluteExpression(Res))
      return true;
    // ML64.EXE writes the low 32 bits without a sign: %(-1) is 4294967295.
    Data = toString(APInt(32, uint32_t(Res)), getLexer().getMasmDefaultRadix(),
                    /*Signed=*/false);
    return false;
  }
  case AsmToken::Less:
  case AsmToken::LessEqual:
  case AsmToken::LessLess:
  case AsmToken::LessGreater:
    return parseAngleBracketString(Data);
  case AsmToken::Identifier: {
    // This must be a text macro; we need to expand it accordingly.
    StringRef ID;
    SMLoc StartLoc = getTok().getLoc();
    if (parseIdentifier(ID))
      return true;
    Data = ID.str();

    if (const MCAsmMacro *M = getContext().lookupMacro(ID.lower());
        M && M->IsFunction && getTok().is(AsmToken::LParen)) {
      Data.clear();
      SMLoc EndLoc;
      if (evaluateMacroFunction(M, StartLoc, Data, EndLoc))
        return true;
      while (getTok().is(AsmToken::Identifier) && !expandMacros())
        ;
      return false;
    }

    bool Expanded = false;
    // The name of a text can be another text, but the end is near for a circle.
    for (unsigned Depth = 0; Depth != AsmMacroMaxNestingDepth; ++Depth) {
      if (ID.equals_insensitive("@version")) {
        // A number elsewhere.
        int64_t Version;
        evaluateBuiltinValue(BI_VERSION, StartLoc)->evaluateAsAbsolute(Version);
        Data = std::to_string(Version);
        Expanded = true;
        break;
      }

      // Try to resolve as a built-in text macro
      auto BuiltinIt = BuiltinSymbolMap.find(ID.lower());
      if (BuiltinIt != BuiltinSymbolMap.end()) {
        std::optional<std::string> BuiltinText =
            evaluateBuiltinTextMacro(BuiltinIt->getValue(), StartLoc);
        if (!BuiltinText) {
          // Not a text macro; break without substituting
          break;
        }
        Data = std::move(*BuiltinText);
        ID = StringRef(Data);
        Expanded = true;
        continue;
      }

      // Try to resolve as a built-in macro function
      auto BuiltinFuncIt = BuiltinFunctionMap.find(ID.lower());
      if (BuiltinFuncIt != BuiltinFunctionMap.end() && !Expanded) {
        Data.clear();
        SMLoc EndLoc;
        if (evaluateBuiltinMacroFunction(BuiltinFuncIt->getValue(), ID, Data,
                                         EndLoc))
          return true;
        Lex();
        return false;
      }

      // Try to resolve as a variable text macro
      auto VarIt = Variables.find(ID.lower());
      if (VarIt != Variables.end()) {
        const Variable &Var = VarIt->getValue();
        if (!Var.IsText) {
          // Not a text macro; break without substituting
          break;
        }
        Data = Var.TextValue;
        ID = StringRef(Data);
        Expanded = true;
        continue;
      }

      break;
    }

    if (!Expanded) {
      // Not a text macro; not usable in TextItem context. Since we haven't used
      // the token, put it back for better error recovery.
      getLexer().UnLex(AsmToken(AsmToken::Identifier, ID));
      return true;
    }
    return false;
  }
  }
  llvm_unreachable("unhandled token kind");
}

/// parseDirectiveAscii:
///   ::= ( .ascii | .asciz | .string ) [ "string" ( , "string" )* ]
bool MasmParser::parseDirectiveAscii(StringRef IDVal, bool ZeroTerminated) {
  auto parseOp = [&]() -> bool {
    std::string Data;
    if (checkForValidSection() || parseEscapedString(Data))
      return true;
    getStreamer().emitBytes(Data);
    if (ZeroTerminated)
      getStreamer().emitBytes(StringRef("\0", 1));
    return false;
  };

  if (parseMany(parseOp))
    return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
  return false;
}

/// Whether the next initializer is a number that is too large for an
/// expression, perhaps with a minus sign.
bool MasmParser::isWideLiteral() {
  const AsmToken Tok = getTok().is(AsmToken::Minus) ? peekTok() : getTok();
  return Tok.is(AsmToken::BigNum) ||
         (Tok.is(AsmToken::Integer) &&
          Tok.getAPIntVal().getActiveBits() > (is64Bit() ? 64 : 32));
}

/// Parse such a number, which cannot be an operand. \p Res is its low part.
bool MasmParser::parseWideLiteral(const MCExpr *&Res, APInt &Value,
                                  bool &Negative) {
  Negative = parseOptionalToken(AsmToken::Minus);
  Value = getTok().getAPIntVal();
  Lex();
  if (isOperator(getTok()))
    return TokError("literal value out of range for an expression");
  Res = MasmConstant(Negative, Value.extractBitsAsZExtValue(
                                   std::min(64U, Value.getBitWidth()), 0))
            .createExpr(getContext());
  return false;
}

bool MasmParser::emitIntValue(const MCExpr *Value, unsigned Size) {
  // ML.EXE: a constant of EXTERN has 16 or 32 bits (ML64.EXE: 32 or 64).
  MCValue Reloc;
  if ((Size == 1 || (Size == 2 && is64Bit())) &&
      Value->evaluateAsRelocatable(Reloc, nullptr) &&
      Reloc.getAddSym() &&
      (isMasmExternalConstant(Reloc.getAddSym()->getName()) ||
       (!is64Bit() && isMasmExternalConstant(
                          Reloc.getAddSym()->getName().drop_front()))))
    return Error(Value->getLoc().isValid() ? Value->getLoc()
                                           : getTok().getLoc(),
                 is64Bit() ? "A2138:invalid data initializer"
                           : "A2004:symbol type conflict");
  // Special case constant expressions to match code generator.
  if (const MCConstantExpr *MCE = dyn_cast<MCConstantExpr>(Value)) {
    MasmConstant Constant = MasmConstant::get(*MCE);
    // (A constant of the first pass has a location of a buffer that is gone.)
    const SMLoc LiteralLoc = SrcMgr.FindBufferContainingLoc(MCE->getLoc())
                                 ? MCE->getLoc()
                                 : getTok().getLoc();
    if (Constant.losesWeakType()) {
      // ML.EXE: without its weak type; less than 8 bytes take the low 32 bits
      // of a positive number, a larger negative one is an error.
      Constant.SizeInBytes = 0;
      Constant.Weak = false;
      if (Size < 8 && Constant.Magnitude > UINT32_MAX) {
        if (Constant.Negative)
          return Error(LiteralLoc, "out of range literal value");
        Constant.Magnitude &= UINT32_MAX;
      }
    }
    const uint64_t IntValue = Constant.getValue();
    const unsigned Bits = 8 * Size;
    const int32_t Low = IntValue;
    // ML.EXE: a value that HIGH, LOW, ... have typed is cut to the size of the
    // data, if that is not smaller than the type.
    if (const unsigned Type = Constant.getType(); Type && Size <= 8) {
      if (Type > Size)
        return Error(LiteralLoc, "out of range literal value");
      getStreamer().emitIntValue(
          Size == 8 ? IntValue : IntValue & maskTrailingOnes<uint64_t>(Bits),
          Size);
      return false;
    }
    if (Size > 8) {
      // TBYTE, XMMWORD and YMMWORD.
      auto Wide = WideValues.find(Value);
      if (Wide != WideValues.end()) {
        getStreamer().emitIntValue(Wide->second.zextOrTrunc(8 * Size));
        return false;
      }
      getStreamer().emitIntValue(IntValue, 8);
      for (unsigned I = 8; I != Size; ++I)
        getStreamer().emitInt8(Constant.Negative ? 0xFF : 0);
      return false;
    }
    // ML64.EXE keeps the low 32 bits of a DWORD. Another one must be within the
    // range of its type, or its negation.
    bool InRange = true;
    if (Size == 4)
      InRange = is64Bit() || Constant.fits32Bits();
    else if (Size < 4)
      InRange = Constant.fits32Bits() && Constant.getMinSize() <= Size &&
                isUIntN(Bits, std::abs(int64_t(Low)));
    else if (Size < 8)
      InRange = isUIntN(Bits, Constant.Magnitude) || isIntN(Bits, IntValue);
    if (!InRange)
      return Error(LiteralLoc, "out of range literal value");
    getStreamer().emitIntValue(isUIntN(Bits, IntValue) || isIntN(Bits, IntValue)
                                   ? IntValue
                                   : IntValue &
                                         maskTrailingOnes<uint64_t>(Bits),
                               Size);
  } else {
    const MCSymbolRefExpr *MSE = dyn_cast<MCSymbolRefExpr>(Value);
    if (MSE && MSE->getSymbol().getName() == "?") {
      // ? initializer; treat as 0.
      for (; Size > 8; Size -= 8)
        getStreamer().emitIntValue(0, 8);
      getStreamer().emitIntValue(0, Size);
    } else if (MCValue Address;
               Size == 8 && !is64Bit() &&
               Value->evaluateAsRelocatable(Address, nullptr) &&
               Address.getAddSym() && !Address.getSubSym()) {
      // An address has 32 bits.
      getStreamer().emitValue(Value, 4, Value->getLoc());
      getStreamer().emitIntValue(0, 4);
    } else if (Size > 8 || !isPowerOf2_32(Size)) {
      // There is no relocation of this size.
      return Error(Value->getLoc(), "expected absolute expression");
    } else {
      getStreamer().emitValue(Value, Size, Value->getLoc());
    }
  }
  return false;
}

/// Check the count of a DUP. It is the length of a variable if this is the
/// first initializer.
bool MasmParser::parseDupCount(const MCExpr *Count, int64_t &Repetitions,
                               unsigned *FirstLength) {
  const auto *MCE = dyn_cast<MCConstantExpr>(Count);
  if (!MCE) {
    if (usesNeverDefined(Count))
      return true;
    return Error(Count->getLoc(),
                 "cannot repeat value a non-constant number of times");
  }
  Repetitions = MCE->getValue();
  if (Repetitions < 0 && negativeDupIsOnce())
    Repetitions = 1;
  if (Repetitions < 0)
    return Error(Count->getLoc(),
                 "cannot repeat value a negative number of times");
  if (FirstLength)
    *FirstLength = Repetitions;
  return false;
}

bool MasmParser::parseScalarInitializer(unsigned Size,
                                        SmallVectorImpl<const MCExpr *> &Values,
                                        unsigned StringPadLength,
                                        unsigned *FirstLength) {
  // ML.EXE: a constant of EXTERN is no TBYTE or wider.
  if (Size > 8 && getTok().is(AsmToken::Identifier) &&
      isMasmExternalConstant(getTok().getString())) {
    const SMLoc Loc = getTok().getLoc();
    eatToEndOfStatement();
    return Error(Loc, "A2138:invalid data initializer");
  }
  if (Size == 1 && getTok().is(AsmToken::String) && !isOperator(peekTok())) {
    std::string Value;
    const SMLoc Loc = getTok().getLoc();
    if (parseEscapedString(Value))
      return true;
    if (Value.empty() && !StringPadLength)
      return Error(Loc, "empty string");
    // Treat each character as an initializer.
    for (const unsigned char CharVal : Value)
      Values.push_back(MCConstantExpr::create(CharVal, getContext()));

    // Pad the string with spaces to the specified length.
    for (size_t i = Value.size(); i < StringPadLength; ++i)
      Values.push_back(MCConstantExpr::create(' ', getContext()));
  } else if (getTok().is(AsmToken::Real) ||
             ((getTok().is(AsmToken::Minus) || getTok().is(AsmToken::Plus)) &&
              peekTok().is(AsmToken::Real))) {
    const SMLoc Loc = getTok().getLoc();
    const StringRef Digits =
        (getTok().is(AsmToken::Real) ? getTok() : peekTok()).getString();
    // (ML.EXE: the bits of a number, 0...r, in 4 bytes only.)
    if ((Size != 4 && Size != 8 && Size != 10) ||
        (Size != 4 && Digits.ends_with_insensitive("r")))
      return Error(Loc, "a real number has 4, 8 or 10 bytes");
    APInt Number;
    if (parseRealValue(Size == 4   ? APFloat::IEEEsingle()
                       : Size == 8 ? APFloat::IEEEdouble()
                                   : APFloat::x87DoubleExtended(),
                       Number))
      return true;
    const MCExpr *Value = MCConstantExpr::create(
        Number.extractBitsAsZExtValue(Size == 4 ? 32 : 64, 0), getContext());
    if (Size == 10)
      WideValues[Value] = Number;
    Values.push_back(Value);
  } else if (isVectorDirective() && getTok().isNot(AsmToken::Question) &&
             getTok().getString() != "?") {
    // ML64.EXE: no numbers (and zeros for a real number); a number of more
    // than 128 bits is too large first.
    const AsmToken Number =
        getTok().is(AsmToken::Minus) ? peekTok() : getTok();
    // (The digits, without the radix suffix.)
    auto Bits = [](StringRef Text) -> unsigned {
      unsigned Radix = 10;
      if (!Text.empty() && !isDigit(Text.back())) {
        const char Suffix = toLower(Text.back());
        Radix = Suffix == 'h'   ? 16
                : Suffix == 'b' || Suffix == 'y' ? 2
                : Suffix == 'o' || Suffix == 'q' ? 8
                                                  : 10;
        Text = Text.drop_back();
      }
      APInt Value;
      return Text.getAsInteger(Radix, Value) ? 0 : Value.getActiveBits();
    };
    printError(getTok().getLoc(),
               (Number.is(AsmToken::Integer) || Number.is(AsmToken::BigNum)) &&
                       Bits(Number.getString()) > 128
                   ? "A2071:initializer magnitude too large for specified size"
                   : "A2138:invalid data initializer");
    eatToEndOfStatement();
    return true;
  } else if (Size > 4 && isWideLiteral()) {
    const SMLoc Loc = getTok().getLoc();
    const AsmToken Literal =
        getTok().is(AsmToken::Minus) ? peekTok() : getTok();
    const MCExpr *Value;
    APInt Number;
    bool Negative;
    if (parseWideLiteral(Value, Number, Negative))
      return true;
    if (Number.getActiveBits() > 8 * Size)
      return Error(Loc, "out of range literal value");
    // ML64.EXE: a decimal number of more than 80 bits is wrong (an error or
    // other bits); a field of a structure has at most 64 bits.
    if (Number.getActiveBits() > 80 &&
        all_of(Literal.getString(), [](char C) { return isDigit(C); }))
      return Error(Loc, "out of range literal value");
    // (The field is there all the same.)
    if (is64Bit() && !StructInProgress.empty() && Number.getActiveBits() > 64)
      printError(Loc, "A2084:constant value too large");
    Number = Number.zextOrTrunc(8 * Size);
    if (Negative)
      Number.negate();
    WideValues[Value] = Number;
    Values.push_back(Value);
  } else {
    const SMLoc Loc = getTok().getLoc();
    const AsmToken Number = getTok().is(AsmToken::Minus) ? peekTok() : getTok();
    const MCExpr *Value;
    SMLoc EndLoc;
    ForwardConstantName.clear();
    {
      const SaveAndRestore InData(InDataInitializer, true);
      // (Of each value, only the first name that is not defined is an error.)
      const SaveAndRestore OneValue(CurrentInstruction, ++NumInstructions);
      if (parseExpression(Value, EndLoc))
        return true;
    }
    if (!ForwardConstantName.empty() && getTok().is(AsmToken::Identifier) &&
        getTok().getString().equals_insensitive("dup"))
      printError(Loc, "A2006:undefined symbol : " + ForwardConstantName);
    // ML64.EXE truncates the value of an expression, but not a number.
    if (Size == 4 && Number.is(AsmToken::Integer) &&
        Number.getAPIntVal().getActiveBits() > 32 &&
        Number.getEndLoc() == EndLoc)
      return Error(Loc, "out of range literal value");
    // In 6 bytes, only a number has more than 32 bits.
    if (Size == 6 && Number.getEndLoc() != EndLoc)
      if (const auto *MCE = dyn_cast<MCConstantExpr>(Value))
        if (!MasmConstant::get(*MCE).fits32Bits())
          return Error(Loc, "out of range literal value");
    // ML.EXE: a literal of a RECORD is cut to the size of the data, if that is
    // not smaller than the record.
    if (auto RecordIt = Number.is(AsmToken::Identifier)
                            ? Records.find(Number.getString().lower())
                            : Records.end();
        RecordIt != Records.end() && RecordIt->second.Size <= Size && Size < 8)
      if (const auto *MCE = dyn_cast<MCConstantExpr>(Value))
        Value = MCConstantExpr::create(
            MCE->getValue() & maskTrailingOnes<uint64_t>(8 * Size),
            getContext());
    if (const auto *MCE = dyn_cast<MCConstantExpr>(Value))
      Value = MasmConstant::get(*MCE).createExpr(getContext(), Loc);
    if (getTok().is(AsmToken::Identifier) &&
        getTok().getString().equals_insensitive("dup")) {
      Lex(); // Eat 'dup'.
      int64_t Repetitions;
      if (parseDupCount(Value, Repetitions, FirstLength))
        return true;

      SmallVector<const MCExpr *, 1> DuplicatedValues;
      if (parseToken(AsmToken::LParen,
                     "parentheses required for 'dup' contents") ||
          // (The ')' closes the DUP; it is not a parenthesis without an opening.)
          parseScalarInstList(Size, DuplicatedValues, AsmToken::RParen) ||
          parseRParen())
        return true;

      for (int i = 0; i < Repetitions; ++i)
        Values.append(DuplicatedValues.begin(), DuplicatedValues.end());
    } else {
      Values.push_back(Value);
    }
  }
  return false;
}

bool MasmParser::parseScalarInstList(unsigned Size,
                                     SmallVectorImpl<const MCExpr *> &Values,
                                     const AsmToken::TokenKind EndToken,
                                     unsigned *FirstLength) {
  while (getTok().isNot(EndToken) &&
         (EndToken != AsmToken::Greater ||
          getTok().isNot(AsmToken::GreaterGreater))) {
    // ML.EXE: after a wrong value, the next one (one message for each).
    if (parseScalarInitializer(Size, Values, /*StringPadLength=*/0,
                               FirstLength)) {
      // (The statement is over if the value took its end.)
      if (getLexer().justConsumedEOL())
        break;
      unsigned Depth = 0;
      while (getTok().isNot(AsmToken::EndOfStatement) &&
             getTok().isNot(AsmToken::Eof)) {
        if (!Depth && (getTok().is(AsmToken::Comma) || getTok().is(EndToken) ||
                       (EndToken == AsmToken::Greater &&
                        getTok().is(AsmToken::GreaterGreater))))
          break;
        if (getTok().is(AsmToken::LParen) || getTok().is(AsmToken::Less) ||
            getTok().is(AsmToken::LCurly) || getTok().is(AsmToken::LBrac))
          ++Depth;
        else if (Depth &&
                 (getTok().is(AsmToken::RParen) ||
                  getTok().is(AsmToken::Greater) ||
                  getTok().is(AsmToken::RCurly) || getTok().is(AsmToken::RBrac)))
          --Depth;
        Lex();
      }
    }
    FirstLength = nullptr;

    // ML.EXE: a parenthesis or bracket that is not open.
    if (EndToken == AsmToken::EndOfStatement) {
      if (getTok().is(AsmToken::RParen))
        return TokError("A2008:syntax error : )");
      if (getTok().is(AsmToken::RBrac))
        return TokError("A2208:missing left parenthesis in expression");
    }

    // If we see a comma, continue, and allow line continuation.
    if (!parseOptionalToken(AsmToken::Comma))
      break;
    // ML.EXE: a value in brackets or braces ends on its line.
    if ((EndToken == AsmToken::Greater || EndToken == AsmToken::RCurly) &&
        getTok().is(AsmToken::EndOfStatement))
      return Error(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
    parseOptionalToken(AsmToken::EndOfStatement);
  }
  return false;
}

bool MasmParser::emitIntegralValues(unsigned Size, const RecordInfo *Record,
                                    unsigned *Count, unsigned *FirstLength) {
  IsSecondPassStatement = true;
  SmallVector<const MCExpr *, 1> Values;
  if (checkForValidSection() ||
      (Record ? parseRecordInstList(*Record, Values, AsmToken::EndOfStatement,
                                    FirstLength)
              : parseScalarInstList(Size, Values, AsmToken::EndOfStatement,
                                    FirstLength)))
    return true;

  for (const auto *Value : Values) {
    emitIntValue(Value, Size);
  }
  if (Count)
    *Count = Values.size();
  return false;
}

// Add a field to the current structure.
bool MasmParser::addIntegralField(StringRef Name, unsigned Size,
                                  const RecordInfo *Record) {
  StructInfo &Struct = StructInProgress.back();
  const unsigned OldNextOffset = Struct.NextOffset;
  const unsigned OldAlignmentSize = Struct.AlignmentSize;
  FieldInfo &Field = Struct.addField(Name, FT_INTEGRAL, Size);
  IntFieldInfo &IntInfo = Field.Contents.IntInfo;

  Field.Type = Size;

  if (Record) {
    Field.RecordName = Record->Name;
    if (parseRecordInstList(*Record, IntInfo.Values, AsmToken::EndOfStatement,
                            &Field.FirstLength)) {
      // ML.EXE: a field of a RECORD that failed is not in the structure.
      if (!Name.empty())
        Struct.FieldsByName.erase(Name.lower());
      Struct.Fields.pop_back();
      Struct.NextOffset = OldNextOffset;
      Struct.AlignmentSize = OldAlignmentSize;
      return true;
    }
  } else if (parseScalarInstList(Size, IntInfo.Values, AsmToken::EndOfStatement,
                                 &Field.FirstLength)) {
    return true;
  }

  Field.SizeOf = Field.Type * IntInfo.Values.size();
  Field.LengthOf = IntInfo.Values.size();
  const unsigned FieldEnd = Field.Offset + Field.SizeOf;
  if (!Struct.IsUnion) {
    Struct.NextOffset = FieldEnd;
  }
  Struct.Size = std::max(Struct.Size, FieldEnd);
  return false;
}

/// parseDirectiveValue
///  ::= (byte | word | ... ) [ expression (, expression)* ]
bool MasmParser::parseDirectiveValue(StringRef IDVal, unsigned Size,
                                     const RecordInfo *Record) {
  const SaveAndRestore Directive(
      DataDirective, DataByTypedef ? DataDirective : IDVal);
  const SaveAndRestore Unnamed(DataUnnamed, true);
  if (StructInProgress.empty()) {
    // Initialize data value.
    if (emitIntegralValues(Size, Record))
      return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
  } else if (addIntegralField("", Size, Record)) {
    return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
  }

  return false;
}

/// parseDirectiveNamedValue
///  ::= name (byte | word | ... ) [ expression (, expression)* ]
bool MasmParser::parseDirectiveNamedValue(StringRef TypeName, unsigned Size,
                                          StringRef Name, SMLoc NameLoc,
                                          unsigned DebugType,
                                          const RecordInfo *Record) {
  if (!DebugType)
    DebugType = getDebugDataType(TypeName);
  const SaveAndRestore Directive(
      DataDirective, DataByTypedef ? DataDirective : TypeName);
  const SaveAndRestore Unnamed(DataUnnamed, false);
  if (StructInProgress.empty()) {
    // Initialize named data value.
    if (checkForValidSection() || checkSymbolName(Name, NameLoc))
      return true;
    MCSymbol *Sym = getContext().parseSymbol(Name);
    getStreamer().emitLabel(Sym);
    unsigned Count;
    AsmTypeInfo Type;
    if (emitIntegralValues(Size, Record, &Count, &Type.FirstLength))
      return addErrorSuffix(" in '" + Twine(TypeName) + "' directive");

    Type.Name = TypeName;
    Type.Size = Size * Count;
    Type.ElementSize = Size;
    Type.Length = Count;
    KnownType[Name.lower()] = Type;
    DebugDatas.push_back({Sym, Name, DebugType});
  } else if (addIntegralField(Name, Size, Record)) {
    return addErrorSuffix(" in '" + Twine(TypeName) + "' directive");
  } else {
    StructInProgress.back().Fields.back().DebugType = DebugType;
  }

  return false;
}

bool MasmParser::parseRealValue(const fltSemantics &Semantics, APInt &Res) {
  // We don't truly support arithmetic on floating point expressions, so we
  // have to manually parse unary prefixes.
  bool IsNeg = false;
  SMLoc SignLoc;
  if (getLexer().is(AsmToken::Minus)) {
    SignLoc = getLexer().getLoc();
    Lexer.Lex();
    IsNeg = true;
  } else if (getLexer().is(AsmToken::Plus)) {
    SignLoc = getLexer().getLoc();
    Lexer.Lex();
  }

  if (Lexer.is(AsmToken::Error))
    return TokError(Lexer.getErr());
  // ML.EXE: only a real number; in a STRUCT, a wrong one is an error where the
  // field takes it.
  auto NotReal = [&](const char *Msg) {
    if (!BadRealDefault)
      return TokError(Msg);
    *BadRealDefault = true;
    unsigned Depth = 0;
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof)) {
      if (getTok().is(AsmToken::LParen))
        ++Depth;
      else if (!Depth && (getTok().is(AsmToken::Comma) ||
                          getTok().is(AsmToken::RParen)))
        break;
      else if (getTok().is(AsmToken::RParen))
        --Depth;
      Lex();
    }
    Res = APInt::getZero(APFloat::semanticsSizeInBits(Semantics));
    return false;
  };
  if (Lexer.is(AsmToken::String) || Lexer.is(AsmToken::LParen) ||
      (Lexer.is(AsmToken::Less) && !InRealField))
    return NotReal("A2187:must use floating-point initializer");
  if (Lexer.isNot(AsmToken::Integer) && Lexer.isNot(AsmToken::Real) &&
      Lexer.isNot(AsmToken::Identifier))
    return TokError("unexpected token in directive");
  if (Lexer.is(AsmToken::Integer) &&
      !getTok().getString().ends_with_insensitive("r"))
    return NotReal(InRealField && !isOperator(peekTok())
                       ? "A2176:floating-point initializer on an integer "
                         "variable"
                       : "A2187:must use floating-point initializer");

  // Convert to an APFloat.
  APFloat Value(Semantics);
  StringRef IDVal = getTok().getString();
  // ML.EXE: a constant of EXTERN is no TBYTE.
  if (getLexer().is(AsmToken::Identifier) && isMasmExternalConstant(IDVal))
    return TokError("A2138:invalid data initializer");
  if (getLexer().is(AsmToken::Identifier)) {
    if (IDVal.equals_insensitive("infinity") || IDVal.equals_insensitive("inf"))
      Value = APFloat::getInf(Semantics);
    else if (IDVal.equals_insensitive("nan"))
      Value = APFloat::getNaN(Semantics, false, ~0);
    else if (IDVal.equals_insensitive("?"))
      Value = APFloat::getZero(Semantics);
    else
      return NotReal("A2187:must use floating-point initializer");
  } else if (IDVal.consume_back("r") || IDVal.consume_back("R")) {
    // MASM hexadecimal floating-point literal; no APFloat conversion needed.
    // To match ML64.exe, ignore the initial sign.
    unsigned SizeInBits = Value.getSizeInBits(Semantics);
    // ML.EXE: one more zero may come first (0BF800000r).
    if (SizeInBits + 4 == (IDVal.size() << 2) && IDVal.starts_with("0"))
      IDVal = IDVal.drop_front();
    if (SizeInBits != (IDVal.size() << 2))
      return TokError("A2138:invalid data initializer");

    // Consume the numeric token.
    Lex();

    Res = APInt(SizeInBits, IDVal, 16);
    // (But not that of a REAL10.)
    if (SizeInBits == 80) {
      if (IsNeg)
        Res.flipBit(79);
      return false;
    }
    if (SignLoc.isValid())
      return Warning(SignLoc, "MASM-style hex floats ignore explicit sign");
    return false;
  } else {
    Expected<APFloat::opStatus> Status =
        Value.convertFromString(IDVal, APFloat::rmNearestTiesToEven);
    if (errorToBool(Status.takeError()))
      return TokError("invalid floating point literal");
    if ((*Status & APFloat::opOverflow) ||
        ((*Status & APFloat::opUnderflow) && Value.isZero()))
      return TokError("real number out of range");
  }
  if (IsNeg)
    Value.changeSign();

  // Consume the numeric token.
  Lex();

  Res = Value.bitcastToAPInt();

  return false;
}

bool MasmParser::parseRealInstList(const fltSemantics &Semantics,
                                   SmallVectorImpl<APInt> &ValuesAsInt,
                                   const AsmToken::TokenKind EndToken,
                                   unsigned *FirstLength) {
  while (getTok().isNot(EndToken) ||
         (EndToken == AsmToken::Greater &&
          getTok().isNot(AsmToken::GreaterGreater))) {
    const AsmToken NextTok = peekTok();
    if (NextTok.is(AsmToken::Identifier) &&
        NextTok.getString().equals_insensitive("dup")) {
      const MCExpr *Value;
      int64_t Repetitions;
      if (parseExpression(Value) || parseToken(AsmToken::Identifier) ||
          parseDupCount(Value, Repetitions, FirstLength))
        return true;

      SmallVector<APInt, 1> DuplicatedValues;
      if (parseToken(AsmToken::LParen,
                     "parentheses required for 'dup' contents") ||
          parseRealInstList(Semantics, DuplicatedValues) || parseRParen())
        return true;

      for (int i = 0; i < Repetitions; ++i)
        ValuesAsInt.append(DuplicatedValues.begin(), DuplicatedValues.end());
    } else {
      APInt AsInt;
      if (parseRealValue(Semantics, AsInt))
        return true;
      // ML.EXE: no expression. (It drops the integer of 1.0 + 2.)
      if (isOperator(getTok()) &&
          (!(getTok().is(AsmToken::Plus) || getTok().is(AsmToken::Minus)) ||
           peekTok().is(AsmToken::Real)))
        return TokError("A2187:must use floating-point initializer");
      ValuesAsInt.push_back(AsInt);
    }
    FirstLength = nullptr;

    // Continue if we see a comma. (Also, allow line continuation.)
    if (!parseOptionalToken(AsmToken::Comma))
      break;
    // ML.EXE: a value in brackets or braces ends on its line.
    if ((EndToken == AsmToken::Greater || EndToken == AsmToken::RCurly) &&
        getTok().is(AsmToken::EndOfStatement))
      return Error(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
    parseOptionalToken(AsmToken::EndOfStatement);
  }

  return false;
}

// Initialize real data values.
bool MasmParser::emitRealValues(const fltSemantics &Semantics, unsigned *Count,
                                unsigned *FirstLength) {
  IsSecondPassStatement = true;
  if (checkForValidSection())
    return true;

  if (getTok().is(AsmToken::EndOfStatement))
    return TokError("A2008:syntax error : in expression");
  SmallVector<APInt, 1> ValuesAsInt;
  if (parseRealInstList(Semantics, ValuesAsInt, AsmToken::EndOfStatement,
                        FirstLength))
    return true;

  for (const APInt &AsInt : ValuesAsInt) {
    getStreamer().emitIntValue(AsInt);
  }
  if (Count)
    *Count = ValuesAsInt.size();
  return false;
}

// Add a real field to the current struct.
bool MasmParser::addRealField(StringRef Name, const fltSemantics &Semantics,
                              size_t Size) {
  StructInfo &Struct = StructInProgress.back();
  FieldInfo &Field = Struct.addField(Name, FT_REAL, Size);
  RealFieldInfo &RealInfo = Field.Contents.RealInfo;

  Field.SizeOf = 0;

  {
    const SaveAndRestore Default(BadRealDefault, &RealInfo.HasBadValue);
    if (parseRealInstList(Semantics, RealInfo.AsIntValues,
                          AsmToken::EndOfStatement, &Field.FirstLength))
      return true;
  }

  Field.Type = RealInfo.AsIntValues.back().getBitWidth() / 8;
  Field.LengthOf = RealInfo.AsIntValues.size();
  Field.SizeOf = Field.Type * Field.LengthOf;

  const unsigned FieldEnd = Field.Offset + Field.SizeOf;
  if (!Struct.IsUnion) {
    Struct.NextOffset = FieldEnd;
  }
  Struct.Size = std::max(Struct.Size, FieldEnd);
  return false;
}

/// parseDirectiveRealValue
///  ::= (real4 | real8 | real10) [ expression (, expression)* ]
bool MasmParser::parseDirectiveRealValue(StringRef IDVal,
                                         const fltSemantics &Semantics,
                                         size_t Size) {
  const SaveAndRestore Directive(
      DataDirective, DataByTypedef ? DataDirective : IDVal);
  const SaveAndRestore Unnamed(DataUnnamed, true);
  if (StructInProgress.empty()) {
    // Initialize data value.
    if (emitRealValues(Semantics))
      return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
  } else if (addRealField("", Semantics, Size)) {
    return addErrorSuffix(" in '" + Twine(IDVal) + "' directive");
  }
  return false;
}

/// parseDirectiveNamedRealValue
///  ::= name (real4 | real8 | real10) [ expression (, expression)* ]
bool MasmParser::parseDirectiveNamedRealValue(StringRef TypeName,
                                              const fltSemantics &Semantics,
                                              unsigned Size, StringRef Name,
                                              SMLoc NameLoc) {
  if (StructInProgress.empty()) {
    // Initialize named data value.
    if (checkForValidSection() || checkSymbolName(Name, NameLoc))
      return true;
    MCSymbol *Sym = getContext().parseSymbol(Name);
    getStreamer().emitLabel(Sym);
    unsigned Count;
    AsmTypeInfo Type;
    if (emitRealValues(Semantics, &Count, &Type.FirstLength))
      return addErrorSuffix(" in '" + TypeName + "' directive");

    Type.Name = TypeName;
    Type.Size = Size * Count;
    Type.ElementSize = Size;
    Type.Length = Count;
    KnownType[Name.lower()] = Type;
    DebugDatas.push_back({Sym, Name, getDebugDataType(TypeName)});
  } else if (addRealField(Name, Semantics, Size)) {
    return addErrorSuffix(" in '" + TypeName + "' directive");
  } else {
    StructInProgress.back().Fields.back().DebugType =
        getDebugDataType(TypeName);
  }
  return false;
}

bool MasmParser::startsWithDup() {
  AsmToken Next[16];
  const size_t Read = Lexer.peekTokens(Next);
  unsigned Depth = getTok().is(AsmToken::LParen);
  for (const AsmToken &Tok : ArrayRef<AsmToken>(Next, Read)) {
    if (Tok.is(AsmToken::LParen))
      ++Depth;
    else if (Tok.is(AsmToken::RParen) && Depth)
      --Depth;
    else if (Tok.is(AsmToken::EndOfStatement) ||
             (!Depth && (Tok.is(AsmToken::Comma) || Tok.is(AsmToken::Greater) ||
                         Tok.is(AsmToken::RCurly))))
      return false;
    else if (!Depth && Tok.is(AsmToken::Identifier) &&
             Tok.getString().equals_insensitive("dup"))
      return true;
  }
  return false;
}

bool MasmParser::parseOptionalAngleBracketOpen() {
  const AsmToken Tok = getTok();
  if (parseOptionalToken(AsmToken::LessLess)) {
    AngleBracketDepth++;
    Lexer.UnLex(AsmToken(AsmToken::Less, Tok.getString().substr(1)));
    return true;
  } else if (parseOptionalToken(AsmToken::LessGreater)) {
    AngleBracketDepth++;
    Lexer.UnLex(AsmToken(AsmToken::Greater, Tok.getString().substr(1)));
    return true;
  } else if (parseOptionalToken(AsmToken::Less)) {
    AngleBracketDepth++;
    return true;
  }

  return false;
}

bool MasmParser::parseAngleBracketClose(const Twine &Msg) {
  const AsmToken Tok = getTok();
  if (parseOptionalToken(AsmToken::GreaterGreater)) {
    Lexer.UnLex(AsmToken(AsmToken::Greater, Tok.getString().substr(1)));
  } else if (parseToken(AsmToken::Greater, Msg)) {
    return true;
  }
  AngleBracketDepth--;
  return false;
}

bool MasmParser::parseFieldInitializer(const FieldInfo &Field,
                                       const IntFieldInfo &Contents,
                                       FieldInitializer &Initializer) {
  SMLoc Loc = getTok().getLoc();

  SmallVector<const MCExpr *, 1> Values;
  if (!Field.RecordName.empty() && Field.LengthOf == 1) {
    uint64_t Value;
    const bool HasRecordName =
        getTok().is(AsmToken::Identifier) &&
        getTok().getString().equals_insensitive(Field.RecordName);
    if (HasRecordName)
      Lex();
    if (HasRecordName ||
        (getTok().isNot(AsmToken::Less) && getTok().isNot(AsmToken::LessLess) &&
         getTok().isNot(AsmToken::LessGreater) &&
         getTok().isNot(AsmToken::LCurly))) {
      // ML64.EXE keeps the value of the definition: it does not use the given
      // one, and does not say so.
      // (Nor does it evaluate it.)
      if (HasRecordName) {
        if (parseRecordInitializer(
                Records.find(Field.RecordName.lower())->second, Value,
                /*Base=*/std::nullopt, /*InExpression=*/true))
          return true;
      } else {
        int Depth = 0;
        while (getTok().isNot(AsmToken::EndOfStatement) &&
               getTok().isNot(AsmToken::Eof) &&
               !(Depth == 0 &&
                 (getTok().is(AsmToken::Comma) ||
                  getTok().is(AsmToken::Greater) ||
                  getTok().is(AsmToken::RCurly)))) {
          if (getTok().is(AsmToken::LParen) || getTok().is(AsmToken::LBrac))
            ++Depth;
          else if (getTok().is(AsmToken::RParen) ||
                   getTok().is(AsmToken::RBrac))
            --Depth;
          Lex();
        }
      }
      IgnoreRestOfStruct = true;
      Values.append(Contents.Values.begin(), Contents.Values.end());
      Initializer = FieldInitializer(std::move(Values));
      return false;
    }
    // (The fields without a value keep those of the default of the field.)
    std::optional<uint64_t> Base;
    if (const auto *Default = dyn_cast_or_null<MCConstantExpr>(
            Contents.Values.empty() ? nullptr : Contents.Values.front()))
      Base = Default->getValue();
    if (parseRecordInitializer(Records.find(Field.RecordName.lower())->second,
                               Value, Base))
      return true;
    Values.push_back(MCConstantExpr::create(Value, getContext()));
  } else if (!Field.RecordName.empty()) {
    const RecordInfo &Record = Records.find(Field.RecordName.lower())->second;
    if (parseOptionalToken(AsmToken::LCurly)) {
      if (parseRecordInstList(Record, Values, AsmToken::RCurly) ||
          parseToken(AsmToken::RCurly))
        return true;
    } else if (parseOptionalAngleBracketOpen()) {
      if (parseRecordInstList(Record, Values, AsmToken::Greater) ||
          parseAngleBracketClose())
        return true;
    } else {
      return Error(Loc, "Cannot initialize array field with scalar value");
    }
  } else if (Field.Type == 1 && Field.LengthOf == 1 &&
             (getTok().is(AsmToken::LCurly) || getTok().is(AsmToken::Less) ||
              getTok().is(AsmToken::LessLess))) {
    return Error(Loc, "A2181:initializer must be a string or single item");
  } else if (parseOptionalToken(AsmToken::LCurly)) {
    if (Field.LengthOf == 1 && Field.Type > 1)
      return scalarFieldWithArrayValue(Loc);
    if (parseScalarInstList(Field.Type, Values, AsmToken::RCurly) ||
        parseToken(AsmToken::RCurly))
      return true;
  } else if (parseOptionalAngleBracketOpen()) {
    if (Field.LengthOf == 1 && Field.Type > 1)
      return scalarFieldWithArrayValue(Loc);
    if (Field.Type == 1 && getTok().is(AsmToken::String))
      return Error(Loc, "A2041:string or text literal too long");
    if (parseScalarInstList(Field.Type, Values, AsmToken::Greater) ||
        parseAngleBracketClose())
      return true;
  } else if (Field.LengthOf > 1 && Field.Type == 1 &&
             getTok().is(AsmToken::String)) {
    if (getTok().getStringContents().empty())
      return Error(Loc, "A2047:empty (null) string");
    if (parseScalarInitializer(Field.Type, Values,
                               /*StringPadLength=*/Field.LengthOf))
      return true;
  } else if (Field.LengthOf > 1 && !startsWithDup()) {
    // ML.EXE: A2181, then A2138, then A2036 with too many or nested values.
    printError(Loc, "A2181:initializer must be a string or single item");
    printError(Loc, "A2138:invalid data initializer");
    if (structFieldHasTooManyValues(Field.LengthOf))
      printError(Loc, "A2036:too many initial values for structure");
    return true;
  } else if (parseScalarInitializer(Field.Type, Values,
                                    /*StringPadLength=*/Field.LengthOf)) {
    return true;
  }

  if (Values.size() > Field.LengthOf) {
    return Error(Loc, Field.Type == 1
                          ? "A2041:string or text literal too long"
                          : "A2036:too many initial values for structure");
  }
  // Default-initialize all remaining values.
  Values.append(Contents.Values.begin() + Values.size(), Contents.Values.end());

  Initializer = FieldInitializer(std::move(Values));
  return false;
}

bool MasmParser::parseFieldInitializer(const FieldInfo &Field,
                                       const RealFieldInfo &Contents,
                                       FieldInitializer &Initializer) {
  const fltSemantics *Semantics;
  switch (Field.Type) {
  case 4:
    Semantics = &APFloat::IEEEsingle();
    break;
  case 8:
    Semantics = &APFloat::IEEEdouble();
    break;
  case 10:
    Semantics = &APFloat::x87DoubleExtended();
    break;
  default:
    llvm_unreachable("unknown real field type");
  }

  SMLoc Loc = getTok().getLoc();

  const SaveAndRestore InField(InRealField, true);
  SmallVector<APInt, 1> AsIntValues;
  if (parseOptionalToken(AsmToken::LCurly)) {
    if (Field.LengthOf == 1)
      return scalarFieldWithArrayValue(Loc);
    if (parseRealInstList(*Semantics, AsIntValues, AsmToken::RCurly) ||
        parseToken(AsmToken::RCurly))
      return true;
  } else if (parseOptionalAngleBracketOpen()) {
    if (Field.LengthOf == 1)
      return scalarFieldWithArrayValue(Loc);
    if (parseRealInstList(*Semantics, AsIntValues, AsmToken::Greater) ||
        parseAngleBracketClose())
      return true;
  } else if (Field.LengthOf > 1) {
    printError(Loc, "A2181:initializer must be a string or single item");
    printError(Loc, "A2138:invalid data initializer");
    if (structFieldHasTooManyValues(Field.LengthOf))
      printError(Loc, "A2036:too many initial values for structure");
    return true;
  } else {
    AsIntValues.emplace_back();
    if (parseRealValue(*Semantics, AsIntValues.back()))
      return true;
  }

  if (AsIntValues.size() > Field.LengthOf) {
    return Error(Loc, "A2036:too many initial values for structure");
  }
  // Default-initialize all remaining values.
  const bool TakesDefault = AsIntValues.size() < Contents.AsIntValues.size();
  AsIntValues.append(Contents.AsIntValues.begin() + AsIntValues.size(),
                     Contents.AsIntValues.end());

  Initializer = FieldInitializer(std::move(AsIntValues));
  Initializer.RealInfo.HasBadValue = TakesDefault && Contents.HasBadValue;
  return false;
}

bool MasmParser::parseFieldInitializer(const FieldInfo &Field,
                                       const StructFieldInfo &Contents,
                                       FieldInitializer &Initializer) {
  SMLoc Loc = getTok().getLoc();

  std::vector<StructInitializer> Initializers;
  if (Field.LengthOf > 1) {
    if (parseOptionalToken(AsmToken::LCurly)) {
      if (parseStructInstList(Contents.Structure, Initializers,
                              AsmToken::RCurly) ||
          parseToken(AsmToken::RCurly))
        return true;
    } else if (parseOptionalAngleBracketOpen()) {
      if (parseStructInstList(Contents.Structure, Initializers,
                              AsmToken::Greater) ||
          parseAngleBracketClose())
        return true;
    } else {
      return Error(Loc, "Cannot initialize array field with scalar value");
    }
  } else {
    Initializers.emplace_back();
    if (parseStructInitializer(Contents.Structure, Initializers.back()))
      return true;
  }

  if (Initializers.size() > Field.LengthOf) {
    return Error(Loc, "Initializer too long for field; expected at most " +
                          std::to_string(Field.LengthOf) + " elements, got " +
                          std::to_string(Initializers.size()));
  }
  // Default-initialize all remaining values.
  llvm::append_range(Initializers, llvm::drop_begin(Contents.Initializers,
                                                    Initializers.size()));

  Initializer = FieldInitializer(std::move(Initializers), Contents.Structure);
  return false;
}

/// ML.EXE: after A2181, A2036 follows with more values than the field or a nested literal.
bool MasmParser::structFieldHasTooManyValues(unsigned LengthOf) {
  // (What follows the bracket just consumed: its values, a literal in it.)
  unsigned Depth = 1, Values = 1;
  bool Nested = false;
  for (unsigned Guard = 0; Guard != 10000; ++Guard) {
    const AsmToken Tok = getTok();
    if (Tok.is(AsmToken::Eof) || Tok.is(AsmToken::EndOfStatement))
      break;
    if (Tok.isNot(AsmToken::String)) {
      for (const char C : Tok.getString()) {
        if (C == '<' || C == '{') {
          Nested |= Depth >= 1;
          ++Depth;
        } else if (C == '>' || C == '}') {
          if (!Depth)
            return Values > LengthOf || Nested;
          if (!--Depth)
            return Values > LengthOf || Nested;
        } else if (C == ',' && Depth == 1) {
          ++Values;
        }
      }
    }
    Lex();
  }
  return Values > LengthOf || Nested;
}

bool MasmParser::parseFieldInitializer(const FieldInfo &Field,
                                       FieldInitializer &Initializer) {
  switch (Field.Contents.FT) {
  case FT_INTEGRAL:
    return parseFieldInitializer(Field, Field.Contents.IntInfo, Initializer);
  case FT_REAL:
    return parseFieldInitializer(Field, Field.Contents.RealInfo, Initializer);
  case FT_STRUCT:
    return parseFieldInitializer(Field, Field.Contents.StructInfo, Initializer);
  }
  llvm_unreachable("Unhandled FieldType enum");
}

bool MasmParser::parseStructInitializer(const StructInfo &Structure,
                                        StructInitializer &Initializer) {
  const AsmToken FirstToken = getTok();

  std::optional<AsmToken::TokenKind> EndToken;
  if (parseOptionalToken(AsmToken::LCurly)) {
    EndToken = AsmToken::RCurly;
  } else if (parseOptionalAngleBracketOpen()) {
    EndToken = AsmToken::Greater;
  } else if (FirstToken.is(AsmToken::Identifier) &&
             FirstToken.getString() == "?") {
    // ? initializer; leave EndToken uninitialized to treat as empty.
    // ML.EXE: not for a field of a structure or a record (A2179, then A2065 or A2008).
    if (StructFieldValues) {
      printError(FirstToken.getLoc(), "A2179:structure improperly initialized");
      return printError(FirstToken.getLoc(), StructFieldDupDepth
                                         ? "A2065:expected : )"
                                         : "A2008:syntax error : in structure");
    }
    if (parseToken(AsmToken::Identifier))
      return true;
  } else {
    // (ML.EXE goes on with a syntax error, as for a RECORD.)
    printError(FirstToken.getLoc(), "Expected struct initializer");
    return printError(FirstToken.getLoc(),
                      StructFieldDupDepth
                          ? "A2065:expected : )"
                          : FirstToken.is(AsmToken::Comma) ||
                                    peekTok().is(AsmToken::Comma)
                                ? "A2008:syntax error : ,"
                                : "A2008:syntax error : in structure");
  }

  auto &FieldInitializers = Initializer.FieldInitializers;
  size_t FieldIndex = 0;
  // ML64.EXE: a structure with an array of records takes no value (and stops
  // at none, A1016).
  if (EndToken && getTok().isNot(*EndToken) &&
      !(*EndToken == AsmToken::Greater &&
        getTok().is(AsmToken::GreaterGreater)) &&
      any_of(Structure.Fields, [](const FieldInfo &Field) {
        return !Field.RecordName.empty() && Field.LengthOf > 1;
      }))
    return Error(FirstToken.getLoc(),
                 "A2177:nested structure improperly initialized");
  // The values that ML64.EXE does not use, after one of a record field.
  size_t IgnoredFrom = Structure.Fields.size();
  auto IsRecordField = [](const FieldInfo &Field) {
    return !Field.RecordName.empty() && Field.LengthOf == 1;
  };
  // ML.EXE: a value ends on its line.
  auto CheckLineEnd = [&] {
    if (getTok().is(AsmToken::EndOfStatement))
      return Error(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
    return false;
  };
  if (EndToken) {
    // Initialize all fields with given initializers.
    while (getTok().isNot(*EndToken) && FieldIndex < Structure.Fields.size()) {
      const FieldInfo &Field = Structure.Fields[FieldIndex++];
      // ML64.EXE: no value for a record field, and more values.
      const AsmToken &Tok = getTok();
      const bool IsEmpty =
          Tok.is(AsmToken::Comma) || Tok.is(AsmToken::LessGreater) ||
          (Tok.is(AsmToken::Less) && peekTok().is(AsmToken::Greater)) ||
          (Tok.is(AsmToken::LCurly) && peekTok().is(AsmToken::RCurly));
      if (parseOptionalToken(AsmToken::Comma)) {
        // Empty initializer; use the default and continue.
        if (IsRecordField(Field))
          return Error(Tok.getLoc(),
                       "A2036:too many initial values for structure");
        FieldInitializers.push_back(Field.Contents);
        if (CheckLineEnd())
          return true;
        continue;
      }
      FieldInitializers.emplace_back(Field.Contents.FT);
      IgnoreRestOfStruct = false;
      if (parseFieldInitializer(Field, FieldInitializers.back()))
        return true;
      if (IgnoreRestOfStruct && IsRecordField(Field) &&
          IgnoredFrom == Structure.Fields.size())
        IgnoredFrom = FieldIndex;

      // Continue if we see a comma.
      SMLoc CommaLoc = getTok().getLoc();
      if (!parseOptionalToken(AsmToken::Comma))
        break;
      if (IsEmpty && IsRecordField(Field))
        return Error(CommaLoc, "A2036:too many initial values for structure");
      if (FieldIndex == Structure.Fields.size())
        return Error(CommaLoc, "'" + Structure.Name +
                                   "' initializer initializes too many fields");
      if (CheckLineEnd())
        return true;
    }
  }
  // Default-initialize all remaining fields.
  for (const FieldInfo &Field : llvm::drop_begin(Structure.Fields, FieldIndex))
    FieldInitializers.push_back(Field.Contents);
  for (size_t I = IgnoredFrom; I < FieldInitializers.size(); ++I)
    FieldInitializers[I] = Structure.Fields[I].Contents;

  if (EndToken) {
    if (*EndToken == AsmToken::Greater)
      return parseAngleBracketClose();

    return parseToken(*EndToken);
  }

  return false;
}

bool MasmParser::parseStructInstList(
    const StructInfo &Structure, std::vector<StructInitializer> &Initializers,
    const AsmToken::TokenKind EndToken, unsigned *FirstLength) {
  while (getTok().isNot(EndToken) ||
         (EndToken == AsmToken::Greater &&
          getTok().isNot(AsmToken::GreaterGreater))) {
    const AsmToken NextTok = peekTok();
    // ML.EXE: no sign before a structure or its count.
    if (getTok().is(AsmToken::Minus))
      return TokError("A2016:expression expected");
    if (NextTok.is(AsmToken::Identifier) &&
        NextTok.getString().equals_insensitive("dup")) {
      const MCExpr *Value;
      int64_t Repetitions;
      if (parseExpression(Value) || parseToken(AsmToken::Identifier) ||
          parseDupCount(Value, Repetitions, FirstLength))
        return true;

      std::vector<StructInitializer> DuplicatedValues;
      if (parseToken(AsmToken::LParen,
                     "parentheses required for 'dup' contents"))
        return true;
      ++StructFieldDupDepth;
      const bool Bad = parseStructInstList(Structure, DuplicatedValues);
      --StructFieldDupDepth;
      if (Bad || parseRParen())
        return true;

      for (int i = 0; i < Repetitions; ++i)
        llvm::append_range(Initializers, DuplicatedValues);
    } else {
      Initializers.emplace_back();
      if (parseStructInitializer(Structure, Initializers.back()))
        return true;
    }
    FirstLength = nullptr;

    // Continue if we see a comma. (Also, allow line continuation.)
    if (!parseOptionalToken(AsmToken::Comma))
      break;
    // ML.EXE: a value in brackets or braces ends on its line.
    if ((EndToken == AsmToken::Greater || EndToken == AsmToken::RCurly) &&
        getTok().is(AsmToken::EndOfStatement))
      return Error(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
    parseOptionalToken(AsmToken::EndOfStatement);
  }

  return false;
}

bool MasmParser::emitFieldValue(const FieldInfo &Field,
                                const IntFieldInfo &Contents) {
  // Default-initialize all values.
  for (const MCExpr *Value : Contents.Values) {
    if (emitIntValue(Value, Field.Type))
      return true;
  }
  return false;
}

bool MasmParser::emitFieldValue(const FieldInfo &Field,
                                const RealFieldInfo &Contents) {
  if (Contents.HasBadValue)
    printError(getTok().getLoc(), "A2187:must use floating-point initializer");
  for (const APInt &AsInt : Contents.AsIntValues) {
    getStreamer().emitIntValue(AsInt);
  }
  return false;
}

bool MasmParser::emitFieldValue(const FieldInfo &Field,
                                const StructFieldInfo &Contents) {
  for (const auto &Initializer : Contents.Initializers) {
    size_t Index = 0, Offset = 0;
    for (const auto &SubField : Contents.Structure.Fields) {
      getStreamer().emitZeros(SubField.Offset - Offset);
      Offset = SubField.Offset + SubField.SizeOf;
      emitFieldInitializer(SubField, Initializer.FieldInitializers[Index++]);
    }
  }
  return false;
}

bool MasmParser::emitFieldValue(const FieldInfo &Field) {
  switch (Field.Contents.FT) {
  case FT_INTEGRAL:
    return emitFieldValue(Field, Field.Contents.IntInfo);
  case FT_REAL:
    return emitFieldValue(Field, Field.Contents.RealInfo);
  case FT_STRUCT:
    return emitFieldValue(Field, Field.Contents.StructInfo);
  }
  llvm_unreachable("Unhandled FieldType enum");
}

bool MasmParser::emitFieldInitializer(const FieldInfo &Field,
                                      const IntFieldInfo &Contents,
                                      const IntFieldInfo &Initializer) {
  for (const auto &Value : Initializer.Values) {
    if (emitIntValue(Value, Field.Type))
      return true;
  }
  // Default-initialize all remaining values.
  for (const auto &Value :
           llvm::drop_begin(Contents.Values, Initializer.Values.size())) {
    if (emitIntValue(Value, Field.Type))
      return true;
  }
  return false;
}

bool MasmParser::emitFieldInitializer(const FieldInfo &Field,
                                      const RealFieldInfo &Contents,
                                      const RealFieldInfo &Initializer) {
  if (Initializer.HasBadValue)
    printError(getTok().getLoc(), "A2187:must use floating-point initializer");
  for (const auto &AsInt : Initializer.AsIntValues) {
    getStreamer().emitIntValue(AsInt);
  }
  // Default-initialize all remaining values.
  for (const auto &AsInt :
       llvm::drop_begin(Contents.AsIntValues, Initializer.AsIntValues.size())) {
    getStreamer().emitIntValue(AsInt);
  }
  return false;
}

bool MasmParser::emitFieldInitializer(const FieldInfo &Field,
                                      const StructFieldInfo &Contents,
                                      const StructFieldInfo &Initializer) {
  for (const auto &Init : Initializer.Initializers) {
    if (emitStructInitializer(Contents.Structure, Init))
      return true;
  }
  // Default-initialize all remaining values.
  for (const auto &Init : llvm::drop_begin(Contents.Initializers,
                                           Initializer.Initializers.size())) {
    if (emitStructInitializer(Contents.Structure, Init))
      return true;
  }
  return false;
}

bool MasmParser::emitFieldInitializer(const FieldInfo &Field,
                                      const FieldInitializer &Initializer) {
  switch (Field.Contents.FT) {
  case FT_INTEGRAL:
    return emitFieldInitializer(Field, Field.Contents.IntInfo,
                                Initializer.IntInfo);
  case FT_REAL:
    return emitFieldInitializer(Field, Field.Contents.RealInfo,
                                Initializer.RealInfo);
  case FT_STRUCT:
    return emitFieldInitializer(Field, Field.Contents.StructInfo,
                                Initializer.StructInfo);
  }
  llvm_unreachable("Unhandled FieldType enum");
}

bool MasmParser::emitStructInitializer(const StructInfo &Structure,
                                       const StructInitializer &Initializer) {
  if (!Structure.Initializable)
    return Error(getLexer().getLoc(),
                 "cannot initialize a value of type '" + Structure.Name +
                     "'; 'org' was used in the type's declaration");
  size_t Index = 0, Offset = 0;
  for (const auto &Init : Initializer.FieldInitializers) {
    const auto &Field = Structure.Fields[Index++];
    getStreamer().emitZeros(Field.Offset - Offset);
    Offset = Field.Offset + Field.SizeOf;
    if (emitFieldInitializer(Field, Init))
      return true;
  }
  // Default-initialize all remaining fields.
  for (const auto &Field : llvm::drop_begin(
           Structure.Fields, Initializer.FieldInitializers.size())) {
    getStreamer().emitZeros(Field.Offset - Offset);
    Offset = Field.Offset + Field.SizeOf;
    if (emitFieldValue(Field))
      return true;
  }
  // Add final padding.
  if (Offset != Structure.Size)
    getStreamer().emitZeros(Structure.Size - Offset);
  return false;
}

// Set data values from initializers.
bool MasmParser::emitStructValues(const StructInfo &Structure, unsigned *Count,
                                  unsigned *FirstLength) {
  IsSecondPassStatement = true;
  std::vector<StructInitializer> Initializers;
  if (parseStructInstList(Structure, Initializers, AsmToken::EndOfStatement,
                          FirstLength))
    return true;

  for (const auto &Initializer : Initializers) {
    if (emitStructInitializer(Structure, Initializer))
      return true;
  }

  if (Count)
    *Count = Initializers.size();
  return false;
}

// Declare a field in the current struct.
bool MasmParser::addStructField(StringRef Name, const StructInfo &Structure) {
  StructInfo &OwningStruct = StructInProgress.back();
  FieldInfo &Field =
      OwningStruct.addField(Name, FT_STRUCT, Structure.AlignmentSize);
  StructFieldInfo &StructInfo = Field.Contents.StructInfo;

  StructInfo.Structure = Structure;
  Field.Type = Structure.Size;

  const SaveAndRestore InField(StructFieldValues, true);
  if (parseStructInstList(Structure, StructInfo.Initializers,
                          AsmToken::EndOfStatement, &Field.FirstLength))
    return true;

  Field.LengthOf = StructInfo.Initializers.size();
  Field.SizeOf = Field.Type * Field.LengthOf;

  const unsigned FieldEnd = Field.Offset + Field.SizeOf;
  if (!OwningStruct.IsUnion) {
    OwningStruct.NextOffset = FieldEnd;
  }
  OwningStruct.Size = std::max(OwningStruct.Size, FieldEnd);

  return false;
}

/// parseDirectiveStructValue
///  ::= struct-id (<struct-initializer> | {struct-initializer})
///                [, (<struct-initializer> | {struct-initializer})]*
bool MasmParser::parseDirectiveStructValue(const StructInfo &Structure,
                                           StringRef Directive, SMLoc DirLoc) {
  if (!Structure.Size)
    return Error(DirLoc, "'" + Twine(Structure.Name) + "' has no fields");
  if (StructInProgress.empty()) {
    if (emitStructValues(Structure))
      return true;
  } else if (addStructField("", Structure)) {
    return addErrorSuffix(" in '" + Twine(Directive) + "' directive");
  }

  return false;
}

/// parseDirectiveNamedValue
///  ::= name (byte | word | ... ) [ expression (, expression)* ]
bool MasmParser::parseDirectiveNamedStructValue(const StructInfo &Structure,
                                                StringRef Directive,
                                                SMLoc DirLoc, StringRef Name) {
  if (!Structure.Size)
    return Error(DirLoc, "'" + Twine(Structure.Name) + "' has no fields");
  if (StructInProgress.empty()) {
    // Initialize named data value.
    if (checkForValidSection() || checkSymbolName(Name, DirLoc))
      return true;
    MCSymbol *Sym = getContext().parseSymbol(Name);
    getStreamer().emitLabel(Sym);
    unsigned Count;
    AsmTypeInfo Type;
    const bool HasValue =
        getTok().is(AsmToken::Less) || getTok().is(AsmToken::LessLess) ||
        getTok().is(AsmToken::LessGreater) || getTok().is(AsmToken::LCurly);
    if (emitStructValues(Structure, &Count, &Type.FirstLength)) {
      // ML.EXE: a variable with a wrong value has its type all the same.
      if (HasValue) {
        Type.Name = Structure.Name;
        Type.Size = Type.ElementSize = Structure.Size;
        Type.Length = Type.FirstLength = 1;
        KnownType[Name.lower()] = Type;
      }
      return true;
    }
    Type.Name = Structure.Name;
    Type.Size = Structure.Size * Count;
    Type.ElementSize = Structure.Size;
    Type.Length = Count;
    KnownType[Name.lower()] = Type;
    DebugDatas.push_back({Sym, Name, getNamedDebugType(Structure.Name)});
  } else if (addStructField(Name, Structure)) {
    return addErrorSuffix(" in '" + Twine(Directive) + "' directive");
  } else {
    StructInProgress.back().Fields.back().DebugType =
        getNamedDebugType(Structure.Name);
  }

  return false;
}

/// parseDirectiveStruct
///  ::= <name> (STRUC | STRUCT | UNION) [fieldAlign] [, NONUNIQUE]
///      (dataDir | generalDir | offsetDir | nestedStruct)+
///      <name> ENDS
////// dataDir = data declaration
////// offsetDir = EVEN, ORG, ALIGN
bool MasmParser::parseDirectiveStruct(StringRef Directive,
                                      DirectiveKind DirKind, StringRef Name,
                                      SMLoc NameLoc) {
  if (StructInProgress.empty() && checkSymbolName(Name, NameLoc))
    return true;

  // We ignore NONUNIQUE; we do not support OPTION M510 or OPTION OLDSTRUCTS
  // anyway, so all field accesses must be qualified.
  AsmToken NextTok = getTok();
  int64_t AlignmentValue = DefaultStructAlignment;
  const bool HasDefaultAlignment = NextTok.is(AsmToken::Comma) ||
                                   NextTok.is(AsmToken::EndOfStatement);
  if (!HasDefaultAlignment && parseAbsoluteExpression(AlignmentValue)) {
    return addErrorSuffix(" in alignment value for '" + Twine(Directive) +
                          "' directive");
  }
  // ML.EXE: 1, 2, 4, 8 or 16 only, said and gone past (0 crashes it).
  if (!isPowerOf2_64(AlignmentValue) || AlignmentValue > 16) {
    printError(NextTok.getLoc(),
               "A2064:structure alignment must be 1, 2, 4, 8, or 16");
    AlignmentValue = DefaultStructAlignment;
  }

  StringRef Qualifier;
  SMLoc QualifierLoc;
  if (parseOptionalToken(AsmToken::Comma)) {
    QualifierLoc = getTok().getLoc();
    if (parseIdentifier(Qualifier))
      return addErrorSuffix(" in '" + Twine(Directive) + "' directive");
    if (!Qualifier.equals_insensitive("nonunique"))
      return Error(QualifierLoc, "A2008:syntax error : " + Qualifier);
  }

  if (parseEOL())
    return addErrorSuffix(" in '" + Twine(Directive) + "' directive");

  StructInProgress.emplace_back(Name, DirKind == DK_UNION, AlignmentValue);
  StructInProgress.back().HasDefaultAlignment = HasDefaultAlignment;
  return false;
}

/// parseDirectiveNestedStruct
///  ::= (STRUC | STRUCT | UNION) [name]
///      (dataDir | generalDir | offsetDir | nestedStruct)+
///      ENDS
bool MasmParser::parseDirectiveNestedStruct(StringRef Directive,
                                            DirectiveKind DirKind) {
  if (StructInProgress.empty())
    return TokError("missing name in top-level '" + Twine(Directive) +
                    "' directive");

  StringRef Name;
  if (getTok().is(AsmToken::Identifier)) {
    Name = getTok().getIdentifier();
    parseToken(AsmToken::Identifier);
  }
  if (parseEOL())
    return addErrorSuffix(" in '" + Twine(Directive) + "' directive");

  // ML64.EXE: without a name its fields are fields of the parent, each one
  // aligned for itself, from the parent's next offset on.
  const StructInfo &ParentStruct = StructInProgress.back();
  StructInfo Structure(Name, DirKind == DK_UNION, ParentStruct.Alignment);
  if (Name.empty())
    Structure.NextOffset = Structure.Size = ParentStruct.NextOffset;
  StructInProgress.push_back(std::move(Structure));
  return false;
}

// ML64.EXE "benign" STRUCT/UNION redefinition: same kind, same field names in
// the same order (case-insensitive), each field of the same kind, element size
// and count (a nested field of the same struct type). Initializers and the
// alignment value are not compared.
static bool isBenignStructRedefinition(const StructInfo &A,
                                       const StructInfo &B) {
  if (A.IsUnion != B.IsUnion || A.Fields.size() != B.Fields.size() ||
      A.FieldsByName.size() != B.FieldsByName.size())
    return false;
  for (const auto &F : A.FieldsByName) {
    auto It = B.FieldsByName.find(F.getKey());
    if (It == B.FieldsByName.end() || It->getValue() != F.getValue())
      return false;
  }
  for (size_t I = 0, E = A.Fields.size(); I != E; ++I) {
    const FieldInfo &X = A.Fields[I], &Y = B.Fields[I];
    if (X.Contents.FT != Y.Contents.FT || X.Type != Y.Type ||
        X.LengthOf != Y.LengthOf || X.SizeOf != Y.SizeOf)
      return false;
    if (X.Contents.FT == FT_STRUCT &&
        (!X.Contents.StructInfo.Structure.Name.equals_insensitive(
             Y.Contents.StructInfo.Structure.Name) ||
         !isBenignStructRedefinition(X.Contents.StructInfo.Structure,
                                     Y.Contents.StructInfo.Structure)))
      return false;
  }
  return true;
}

bool MasmParser::parseDirectiveEnds(StringRef Name, SMLoc NameLoc) {
  // ML.EXE: the ENDS of another name, or without a STRUCT, ends the file.
  if (StructInProgress.empty() ||
      StructInProgress.back().Name.compare_insensitive(Name))
    return Error(NameLoc, "A1010:unmatched block nesting : " + Name);
  if (StructInProgress.size() > 1)
    return Error(NameLoc, "unexpected name in nested ENDS directive");
  StructInfo Structure = StructInProgress.pop_back_val();
  // Pad to make the structure's size divisible by the smaller of its alignment
  // and the size of its largest field. ML64.EXE: with the alignment of /Zp only
  // the fields that are structures count.
  // (It has no field if the only ones had errors.)
  Structure.Size = llvm::alignTo(
      Structure.Size,
      std::max(1U, std::min(Structure.Alignment,
                            Structure.HasDefaultAlignment
                                ? Structure.StructAlignmentSize
                                : Structure.AlignmentSize)));
  // ML64.EXE accepts a benign redefinition and keeps the first definition
  // (its initializers and alignment); anything else is A2161/A2163/A2164.
  auto Prev = Structs.find(Name.lower());
  if (Prev == Structs.end()) {
    Prev = Structs.try_emplace(Name.lower(), std::move(Structure)).first;
    DebugUDTs.push_back({Prev->second.Name, getNamedDebugType(Name),
                         /*IsTypedef=*/false});
  } else if (!isBenignStructRedefinition(Prev->second, Structure))
    return Error(NameLoc, "non-benign structure redefinition: '" + Name + "'");

  if (parseEOL())
    return addErrorSuffix(" in ENDS directive");

  return false;
}

bool MasmParser::parseDirectiveNestedEnds() {
  if (StructInProgress.empty())
    return TokError("ENDS directive without matching STRUC/STRUCT/UNION");
  if (StructInProgress.size() == 1)
    return TokError("missing name in top-level ENDS directive");

  if (parseEOL())
    return addErrorSuffix(" in nested ENDS directive");

  // (ML64.EXE does not pad its end.)
  StructInfo Structure = StructInProgress.pop_back_val();

  StructInfo &ParentStruct = StructInProgress.back();
  if (Structure.Name.empty()) {
    // Anonymous substructures' fields are addressed as if they belong to the
    // parent structure - so we transfer them to the parent here.
    const size_t OldFields = ParentStruct.Fields.size();
    ParentStruct.Fields.insert(
        ParentStruct.Fields.end(),
        std::make_move_iterator(Structure.Fields.begin()),
        std::make_move_iterator(Structure.Fields.end()));
    for (const auto &FieldByName : Structure.FieldsByName) {
      ParentStruct.FieldsByName[FieldByName.getKey()] =
          FieldByName.getValue() + OldFields;
    }

    // (The offsets are those in the parent already.)
    if (!ParentStruct.IsUnion)
      ParentStruct.NextOffset = Structure.Size;
    ParentStruct.Size = std::max(ParentStruct.Size, Structure.Size);
    ParentStruct.StructAlignmentSize = std::max(
        ParentStruct.StructAlignmentSize, Structure.StructAlignmentSize);
  } else {
    // ML64.EXE aligns it only for the structures in it.
    FieldInfo &Field = ParentStruct.addField(Structure.Name, FT_STRUCT,
                                             Structure.StructAlignmentSize);
    StructFieldInfo &StructInfo = Field.Contents.StructInfo;
    Field.Type = Structure.Size;
    Field.LengthOf = 1;
    Field.SizeOf = Structure.Size;

    const unsigned StructureEnd = Field.Offset + Field.SizeOf;
    if (!ParentStruct.IsUnion) {
      ParentStruct.NextOffset = StructureEnd;
    }
    ParentStruct.Size = std::max(ParentStruct.Size, StructureEnd);

    StructInfo.Structure = Structure;
    StructInfo.Initializers.emplace_back();
    auto &FieldInitializers = StructInfo.Initializers.back().FieldInitializers;
    for (const auto &SubField : Structure.Fields) {
      FieldInitializers.push_back(SubField.Contents);
    }
  }
  ParentStruct.AlignmentSize =
      std::max(ParentStruct.AlignmentSize, Structure.AlignmentSize);

  return false;
}

/// parseDirectiveOrg
///  ::= org expression
bool MasmParser::parseDirectiveOrg() {
  const MCExpr *Offset;
  SMLoc OffsetLoc = Lexer.getLoc();
  if (checkForValidSection() || parseExpression(Offset))
    return true;
  if (parseEOL())
    return addErrorSuffix(" in 'org' directive");

  if (StructInProgress.empty()) {
    // Not in a struct; change the offset for the next instruction or data
    if (checkForValidSection())
      return addErrorSuffix(" in 'org' directive");

    getStreamer().emitValueToOffset(Offset, 0, OffsetLoc);
  } else {
    // Offset the next field of this struct
    StructInfo &Structure = StructInProgress.back();
    int64_t OffsetRes;
    if (!Offset->evaluateAsAbsolute(OffsetRes, getStreamer().getAssemblerPtr()))
      return Error(OffsetLoc,
                   "expected absolute expression in 'org' directive");
    if (OffsetRes < 0)
      return Error(
          OffsetLoc,
          "expected non-negative value in struct's 'org' directive; was " +
              std::to_string(OffsetRes));
    Structure.NextOffset = static_cast<unsigned>(OffsetRes);

    // ORG-affected structures cannot be initialized
    Structure.Initializable = false;
  }

  return false;
}

bool MasmParser::emitAlignTo(int64_t Alignment, SMLoc Loc) {
  if (StructInProgress.empty()) {
    // Not in a struct; align the next instruction or data
    if (checkForValidSection())
      return true;

    // Check whether we should use optimal code alignment for this align
    // directive.
    const MCSection *Section = getStreamer().getCurrentSection().first;
    // ML.EXE: not more than the alignment of the segment.
    if (uint64_t(Alignment) > Section->getAlign().value())
      return Error(Loc, "A2189:invalid combination with segment alignment : " +
                            Twine(Alignment));
    if (MAI.useCodeAlign(*Section)) {
      getStreamer().emitCodeAlignment(Align(Alignment),
                                      getTargetParser().getSTI(),
                                      /*MaxBytesToEmit=*/0);
    } else {
      // FIXME: Target specific behavior about how the "extra" bytes are filled.
      getStreamer().emitValueToAlignment(Align(Alignment), /*Value=*/0,
                                         /*ValueSize=*/1,
                                         /*MaxBytesToEmit=*/0);
    }
  } else {
    // Align the next field of this struct
    StructInfo &Structure = StructInProgress.back();
    Structure.NextOffset = llvm::alignTo(Structure.NextOffset, Alignment);
  }

  return false;
}

/// parseDirectiveAlign
///  ::= align expression
bool MasmParser::parseDirectiveAlign() {
  SMLoc AlignmentLoc = getLexer().getLoc();
  int64_t Alignment;

  // Ignore empty 'align' directives.
  if (getTok().is(AsmToken::EndOfStatement)) {
    return Warning(AlignmentLoc,
                   "align directive with no operand is ignored") &&
           parseEOL();
  }
  if (parseAbsoluteExpression(Alignment) || parseEOL())
    return addErrorSuffix(" in align directive");

  // Always emit an alignment here even if we throw an error.
  bool ReturnVal = false;

  // Reject alignments that aren't either a power of two or zero, for ML.exe
  // compatibility. Alignment of zero is silently rounded up to one.
  if (Alignment == 0)
    Alignment = 1;
  if (!isPowerOf2_64(Alignment))
    ReturnVal |= Error(AlignmentLoc, "alignment must be a power of 2; was " +
                                         std::to_string(Alignment));

  if (emitAlignTo(Alignment, AlignmentLoc))
    ReturnVal |= addErrorSuffix(" in align directive");

  return ReturnVal;
}

/// parseDirectiveEven
///  ::= even
bool MasmParser::parseDirectiveEven() {
  const SMLoc Loc = getTok().getLoc();
  if (parseEOL() || emitAlignTo(2, Loc))
    return addErrorSuffix(" in even directive");

  return false;
}

/// parseDirectiveMacro
/// ::= name macro [parameters]
///     ["LOCAL" identifiers]
///   parameters ::= parameter [, parameter]*
///   parameter ::= name ":" qualifier
///   qualifier ::= "req" | "vararg" | "=" macro_argument
bool MasmParser::parseDirectiveMacro(StringRef Name, SMLoc NameLoc) {
  // ML.EXE: a parameter or a local keeps its name, also that of a text macro.
  const SaveAndRestore InHeader(InMacroHeader, true);
  MCAsmMacroParameters Parameters;
  while (getLexer().isNot(AsmToken::EndOfStatement)) {
    if (!Parameters.empty() && Parameters.back().Vararg)
      return Error(Lexer.getLoc(),
                   "Vararg parameter '" + Parameters.back().Name +
                       "' should be last in the list of parameters");

    MCAsmMacroParameter Parameter;
    if (parseIdentifier(Parameter.Name))
      return TokError("expected identifier in 'macro' directive");

    // Emit an error if two (or more) named parameters share the same name.
    for (const MCAsmMacroParameter& CurrParam : Parameters)
      if (CurrParam.Name.equals_insensitive(Parameter.Name))
        return TokError("macro '" + Name + "' has multiple parameters"
                        " named '" + Parameter.Name + "'");

    if (Lexer.is(AsmToken::Colon)) {
      Lex();  // consume ':'

      if (parseOptionalToken(AsmToken::Equal)) {
        // Default value
        SMLoc ParamLoc;

        ParamLoc = Lexer.getLoc();
        std::string Value;
        if (parseMacroArgument(Value))
          return true;
        if (!Value.empty())
          Parameter.Value.emplace_back(AsmToken::String,
                                       getContext().allocateString(Value));
      } else {
        SMLoc QualLoc;
        StringRef Qualifier;

        QualLoc = Lexer.getLoc();
        if (parseIdentifier(Qualifier))
          return Error(QualLoc, "missing parameter qualifier for "
                                "'" +
                                    Parameter.Name + "' in macro '" + Name +
                                    "'");

        if (Qualifier.equals_insensitive("req"))
          Parameter.Required = true;
        else if (Qualifier.equals_insensitive("vararg"))
          Parameter.Vararg = true;
        else
          return Error(QualLoc,
                       Qualifier + " is not a valid parameter qualifier for '" +
                           Parameter.Name + "' in macro '" + Name + "'");
      }
    }

    Parameters.push_back(std::move(Parameter));

    if (getLexer().is(AsmToken::Comma))
      Lex();
  }

  // Eat just the end of statement.
  Lexer.Lex();

  std::vector<std::string> Locals;
  if (getTok().is(AsmToken::Identifier) &&
      getTok().getIdentifier().equals_insensitive("local")) {
    Lex(); // Eat the LOCAL directive.

    StringRef ID;
    while (true) {
      if (parseIdentifier(ID))
        return true;
      Locals.push_back(ID.lower());

      // If we see a comma, continue (and allow line continuation).
      if (!parseOptionalToken(AsmToken::Comma))
        break;
      parseOptionalToken(AsmToken::EndOfStatement);
    }
  }

  // Consuming deferred text, so use Lexer.Lex to ignore Lexing Errors.
  AsmToken EndToken, StartToken = getTok();
  unsigned MacroDepth = 0;
  bool IsMacroFunction = false;
  // Lex the macro definition.
  while (true) {
    // Ignore Lexing errors in macros.
    while (Lexer.is(AsmToken::Error)) {
      Lexer.Lex();
    }

    // Check whether we have reached the end of the file.
    if (getLexer().is(AsmToken::Eof))
      return Error(
          SMLoc::getFromPointer(SrcMgr.getMemoryBuffer(SrcMgr.getMainFileID())
                                    ->getBufferEnd()),
          "A1008:unmatched macro nesting");

    // Otherwise, check whether we have reached the 'endm'... and determine if
    // this is a macro function.
    if (getLexer().is(AsmToken::Identifier)) {
      if (getTok().getIdentifier().equals_insensitive("endm")) {
        if (MacroDepth == 0) { // Outermost macro.
          EndToken = getTok();
          Lexer.Lex();
          if (getLexer().isNot(AsmToken::EndOfStatement))
            return TokError("unexpected token in '" + EndToken.getIdentifier() +
                            "' directive");
          break;
        } else {
          // Otherwise we just found the end of an inner macro.
          --MacroDepth;
        }
      } else if (getTok().getIdentifier().equals_insensitive("exitm")) {
        if (MacroDepth == 0 && peekTok().isNot(AsmToken::EndOfStatement)) {
          IsMacroFunction = true;
        }
      } else if (isMacroLikeDirective()) {
        // We allow nested macros. Those aren't instantiated until the
        // outermost macro is expanded so just ignore them for now.
        ++MacroDepth;
      }
    }

    // Otherwise, go to the next line.
    eatToEndOfLine();
  }

  // ML64.EXE: the new definition replaces the old one.
  getContext().undefineMacro(Name.lower());

  const char *BodyStart = masmEpBodyStart(StartToken);
  const char *BodyEnd = EndToken.getLoc().getPointer();
  StringRef Body = StringRef(BodyStart, BodyEnd - BodyStart);
  MCAsmMacro Macro(Name, Body, std::move(Parameters), std::move(Locals),
                   IsMacroFunction);
  DEBUG_WITH_TYPE("asm-macros", dbgs() << "Defining new macro:\n";
                  Macro.dump());
  getContext().defineMacro(Name.lower(), std::move(Macro));
  return false;
}

/// parseDirectiveExitMacro
/// ::= "exitm" [textitem]
bool MasmParser::parseDirectiveExitMacro(SMLoc DirectiveLoc,
                                         StringRef Directive,
                                         std::string &Value) {
  SMLoc EndLoc = getTok().getLoc();
  if (getTok().isNot(AsmToken::EndOfStatement) && parseTextItem(Value))
    return Error(EndLoc,
                 "unable to parse text item in '" + Directive + "' directive");
  eatToEndOfStatement();

  if (!isInsideMacroInstantiation())
    return TokError("unexpected '" + Directive + "' in file, "
                                                 "no current macro definition");

  // Exit all conditionals that are active in the current macro.
  while (TheCondStack.size() != ActiveMacros.back()->CondStackDepth) {
    TheCondState = TheCondStack.back();
    TheCondStack.pop_back();
  }

  handleMacroExit();
  return false;
}

/// parseDirectiveEndMacro
/// ::= endm
bool MasmParser::parseDirectiveEndMacro(StringRef Directive) {
  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("unexpected token in '" + Directive + "' directive");

  // If we are inside a macro instantiation, terminate the current
  // instantiation.
  if (isInsideMacroInstantiation()) {
    handleMacroExit();
    return false;
  }

  // Otherwise, this .endmacro is a stray entry in the file; well formed
  // .endmacro directives are handled during the macro definition parsing.
  return TokError("unexpected '" + Directive + "' in file, "
                                               "no current macro definition");
}

/// parseDirectivePurgeMacro
/// ::= purge identifier ( , identifier )*
bool MasmParser::parseDirectivePurgeMacro(SMLoc DirectiveLoc) {
  StringRef Name;
  while (true) {
    SMLoc NameLoc;
    if (parseTokenLoc(NameLoc) ||
        check(parseIdentifier(Name), NameLoc,
              "expected identifier in 'purge' directive"))
      return true;

    DEBUG_WITH_TYPE("asm-macros", dbgs()
                                      << "Un-defining macro: " << Name << "\n");
    if (!getContext().lookupMacro(Name.lower()))
      return Error(NameLoc, "macro '" + Name + "' is not defined");
    getContext().undefineMacro(Name.lower());

    if (!parseOptionalToken(AsmToken::Comma))
      break;
    parseOptionalToken(AsmToken::EndOfStatement);
  }

  return false;
}

/// parseDirectiveExtern
///  ::= ( "extern" | "externdef" ) [lang] name ":" type { "," ... }
/// The symbols of EXTERNDEF can be defined here, and are in the object file
/// only if they are, or if something refers to them.
bool MasmParser::parseDirectiveExtern(bool IsDefinedHere) {
  auto parseOp = [&]() -> bool {
    const std::optional<MasmLanguage> Lang = parseOptionalLanguage();
    StringRef Name;
    SMLoc NameLoc = getTok().getLoc();
    if (parseIdentifier(Name))
      return Error(NameLoc, "expected name");
    adoptDefinitionSpelling(Name);
    auto *Sym = static_cast<MCSymbolCOFF *>(getContext().parseSymbol(Name));
    if (parseToken(AsmToken::Colon))
      return true;

    SMLoc TypeLoc = getTok().getLoc();
    std::optional<unsigned> ParamBytes;
    QualifiedType Type;
    if (getTok().isNot(AsmToken::Identifier))
      return Error(TypeLoc, "expected type");
    // ML.EXE: a constant cannot become a variable, and the reverse.
    if (ExternSymbols.count(Sym) &&
        getTok().getString().equals_insensitive("abs") !=
            ExternConstants.contains(Name.lower()))
      return Error(NameLoc, "A2004:symbol type conflict : " + Name);
    if (getTok().getString().equals_insensitive("abs")) {
      // A constant, which the linker knows.
      Lex();
      ExternConstants.insert(Name.lower());
    } else if (parseQualifiedType(Type)) {
      return true;
    } else if (Type.Kind == QualifiedType::QT_PROTO) {
      const MasmPrototype &Prototype = Prototypes[Type.Prototype];
      if (setPrototype(Sym, Prototype, Name, NameLoc))
        return true;
      ParamBytes = Prototype.getParamBytes(4);
      Sym->setType(COFF::IMAGE_SYM_DTYPE_FUNCTION
                   << COFF::SCT_COMPLEX_TYPE_SHIFT);
      DebugExternTypes.push_back(Type.DebugType);
      decorateName(Sym, Name, Prototype.Language, ParamBytes);
    } else if (Type.Kind != QualifiedType::QT_CODE) {
      AsmTypeInfo Info;
      Info.Name = Type.Name;
      Info.Size = Info.ElementSize = Type.Size;
      Info.Length = 1;
      KnownType.try_emplace(Name.lower(), Info);
      if (Type.Kind == QualifiedType::QT_POINTER)
        DebugExternTypes.push_back(Type.DebugType);
    } else {
      if (Type.Far)
        HasExternFar = true;
      else
        ExternNearLabels.push_back(Sym);
      ExternCodeSymbols.insert(Sym);
    }

    ExternSymbols.insert(Sym);
    if (!ParamBytes && !ProcSymbols.count(Sym))
      decorateName(Sym, Name, Lang.value_or(Language));
    if (!IsDefinedHere) {
      PlainExterns.insert(Sym);
      Sym->setExternal(true);
      getStreamer().emitSymbolAttribute(Sym, MCSA_Extern);
    } else if (Sym->isDefined()) {
      getStreamer().emitSymbolAttribute(Sym, MCSA_Global);
    } else {
      Sym->setExternal(true);
      PublicSymbols.insert(Sym);
    }

    return false;
  };

  if (parseMany(parseOp))
    return addErrorSuffix(" in directive 'extern'");
  return false;
}

/// parseDirectiveSymbolAttribute
///  ::= { ".globl", ".weak", ... } [ identifier ( , identifier )* ]
bool MasmParser::parseDirectiveSymbolAttribute(MCSymbolAttr Attr) {
  auto parseOp = [&]() -> bool {
    const std::optional<MasmLanguage> Lang = parseOptionalLanguage();
    SMLoc Loc = getTok().getLoc();
    StringRef Name;
    if (parseIdentifier(Name))
      return Error(Loc, "expected identifier");
    MCSymbol *Sym = getContext().parseSymbol(Name);

    // Assembler local symbols don't make any sense here. Complain loudly.
    if (Sym->isTemporary())
      return Error(Loc, "non-local symbol required");
    // ML.EXE: a constant of EXTERN is not made public.
    if (Attr == MCSA_Global && isMasmExternalConstant(Name))
      return Error(Loc, "A2005:symbol redefinition : " + Name);
    if (Attr == MCSA_Global)
      noteReferenceAt(Sym, Name, Loc);

    if (Lang) {
      PublicLanguages[Sym] = *Lang;
      PublicLanguageLocs[Sym] = Loc;
    }
    // PROC knows better.
    auto ProcIt = ProcSymbols.find(Sym);
    if (Lang && ProcIt != ProcSymbols.end() && *Lang != ProcIt->second)
      return Error(Loc, "the language type of '" + Name +
                            "' differs from that of PROC");
    if (ProcIt == ProcSymbols.end())
      decorateName(Sym, Name, Lang.value_or(Language));
    if (!getStreamer().emitSymbolAttribute(Sym, Attr))
      return Error(Loc, "unable to emit symbol attribute");
    if (Attr == MCSA_Global)
      PublicSymbols.insert(Sym);
    return false;
  };

  if (parseMany(parseOp))
    return addErrorSuffix(" in directive");
  return false;
}

/// parseMasmComm
///  ::= COMM [language] [NEAR|FAR] name:type[:count] [, ...]
/// A communal variable: an external symbol whose value is its size in bytes,
/// the size of the type (or a constant) times the count.
/// parseDirectiveSafeSEH
///  ::= ".safeseh" name
/// ML.EXE: with /safeseh the PROC (or EXTERN code label, or PROTO) is an
/// exception handler in .sxdata; it can come later. ML64.EXE has no .SAFESEH.
bool MasmParser::parseDirectiveSafeSEH(SMLoc DirectiveLoc) {
  if (is64Bit()) {
    eatToEndOfStatement();
    return Error(DirectiveLoc, "A2008:syntax error : .");
  }
  auto SyntaxError = [&](AsmToken Tok) {
    std::string What = getMasmTokenAt(Tok.getLoc().getPointer());
    if (Tok.is(AsmToken::String))
      What = Tok.getStringContents().str();
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
    return Error(Tok.getLoc(), "A2008:syntax error : " + What);
  };
  if (getTok().isNot(AsmToken::Identifier))
    return SyntaxError(getTok());
  const AsmToken NameTok = getTok();
  Lex();
  if (getTok().isNot(AsmToken::EndOfStatement))
    return SyntaxError(getTok());
  // ML.EXE: its messages are on the statement before (and so once for
  // .SAFESEH lines in a row).
  const SMLoc Line = ActiveMacros.empty()
                         ? getMasmPreviousStatementLoc(DirectiveLoc)
                         : ActiveMacros.front()->InstantiationLoc;
  if (!getContext().getTargetOptions().X86MasmSafeSEH)
    return SafeSEHWarnings.insert(Line.getPointer()).second &&
           Warning(Line, "A4024:directive ignored without /safeseh switch");
  SafeSEHHandlers.push_back({getContext().parseSymbol(NameTok.getString()),
                             Line, NameTok.getString().str()});
  return false;
}

/// The start of the line of the statement before the one at \p Loc that
/// ML.EXE puts its line number on: past empty lines, comments and the
/// statements that leave it (as ML.EXE 14.51 shows: the simplified segments,
/// EXTERN, PROTO, OPTION, TYPEDEF, RECORD, '=', TEXTEQU, LABEL, ORG, the
/// conditionals, macro definitions and the body of a STRUCT, whose first line
/// counts); \p Loc if there is none.
/// ML.EXE opens a PROC whose parameter has a wrong type or name, but not one
/// with a syntax error (the pending errors say which).
bool MasmParser::opensAfterParameterError() {
  return none_of(PendingErrors, [&](const MCPendingError &E) {
           return StringRef(
                      getMasmErrorText(E.Msg, is64Bit(), E.Loc.getPointer()))
               .starts_with("A2008:");
         });
}

SMLoc MasmParser::getMasmPreviousStatementLoc(SMLoc Loc) const {
  const unsigned Buf = SrcMgr.FindBufferContainingLoc(Loc);
  if (!Buf)
    return Loc;
  const char *Begin = SrcMgr.getMemoryBuffer(Buf)->getBufferStart();
  const char *P = Loc.getPointer();
  while (P > Begin && P[-1] != '\n')
    --P;
  // The line before P, without its comment, and its first two words.
  StringRef Text;
  std::string W1, W2;
  const char *Start = P;
  auto Previous = [&] {
    if (P == Begin)
      return false;
    const char *End = P - 1;
    Start = End;
    while (Start > Begin && Start[-1] != '\n')
      --Start;
    P = Start;
    Text = StringRef(Start, End - Start).split(';').first.trim();
    auto IsSpace = [](char C) { return isSpace(C); };
    const StringRef First = Text.take_until(IsSpace);
    const StringRef Second =
        Text.drop_front(First.size()).ltrim().take_until(IsSpace);
    W1 = First.lower();
    W2 = Second.lower();
    return true;
  };
  while (Previous()) {
    if (Text.empty())
      continue;
    if (W2 == "ends") {
      // The body of a STRUCT up to its first line (else a segment).
      const char *Here = P;
      const std::string Name = W1;
      bool Found = false;
      while (Previous())
        if (W1 == Name &&
            (W2 == "struct" || W2 == "struc" || W2 == "union")) {
          Found = true;
          break;
        }
      if (Found)
        return SMLoc::getFromPointer(Start);
      P = Here;
      continue;
    }
    if (W1 == "endm") {
      while (Previous())
        if (W2 == "macro")
          break;
      continue;
    }
    if (StringRef(W1).contains('=') ||
        StringSwitch<bool>(W1)
            .Cases({".code", ".data", ".data?", ".const", ".safeseh"}, true)
            .Cases({".fardata", ".fardata?", ".stack", "extern", "extrn"}, true)
            .Cases({"externdef", "option", "includelib", "org", "title"}, true)
            .Cases({"subtitle", "subttl", "page", "if", "ifdef", "ifndef"}, true)
            .Cases({"ifb", "ifnb", "ifidn", "ifidni", "ifdif", "ifdifi"}, true)
            .Cases({"ife", "else", "elseif", "endif", ".list", ".nolist"}, true)
            .Cases({".listall", ".xlist", ".listmacro", ".listmacroall"}, true)
            .Cases({".nolistmacro", ".lall", ".sall", ".xall", ".listif"}, true)
            .Cases({".nolistif", ".lfcond", ".sfcond", ".tfcond", ".cref"}, true)
            .Cases({".nocref", ".xcref"}, true)
            .Default(false) ||
        StringSwitch<bool>(W2)
            .Cases({"typedef", "record", "=", "textequ", "catstr"}, true)
            .Cases({"substr", "instr", "sizestr", "label", "proto"}, true)
            .Default(false))
      continue;
    return SMLoc::getFromPointer(Start);
  }
  return Loc;
}

/// ML.EXE: a .SAFESEH handler is a PROC in code, an EXTERN of NEAR, FAR or
/// PROC, or a PROTO.
void MasmParser::checkSafeSEH() {
  llvm::erase_if(SafeSEHHandlers, [&](const SafeSEHHandler &H) {
    MCSymbol *Sym = H.Sym;
    bool Valid;
    if (Sym->isInSection())
      Valid = ProcSymbols.count(Sym) &&
              (static_cast<const MCSectionCOFF &>(Sym->getSection())
                   .getCharacteristics() &
               COFF::IMAGE_SCN_MEM_EXECUTE);
    else
      Valid = !Sym->isVariable() &&
              (ExternCodeSymbols.count(Sym) || SymbolPrototypes.count(Sym));
    if (!Valid)
      printError(H.Loc, "A2216:.SAFESEH argument must be a PROC in an "
                        "executable segment : " +
                            H.Name);
    return !Valid;
  });
  // (Once each.)
  SmallPtrSet<const MCSymbol *, 8> Seen;
  llvm::erase_if(SafeSEHHandlers, [&](const SafeSEHHandler &H) {
    return !Seen.insert(H.Sym).second;
  });
}

bool MasmParser::parseMasmComm() {
  auto parseOp = [&]() -> bool {
    const std::optional<MasmLanguage> Lang = parseOptionalLanguage();
    // The distance: in 64 bits none, in 32 bits NEAR (FAR is no flat one).
    if (getTok().is(AsmToken::Identifier) && peekTok().is(AsmToken::Identifier)) {
      const StringRef Distance = getTok().getString();
      if (Distance.equals_insensitive("near") ||
          Distance.equals_insensitive("far")) {
        if (is64Bit())
          return TokError("A2008:syntax error : " + Distance);
        // (ML.EXE defines the variable all the same.)
        if (Distance.equals_insensitive("far"))
          printError(getTok().getLoc(),
                     "A2211:FAR not allowed in flat model comm variables");
        Lex();
      }
    }
    const SMLoc NameLoc = getTok().getLoc();
    StringRef Name;
    if (getTok().isNot(AsmToken::Identifier) || parseIdentifier(Name))
      return TokError("A2008:syntax error : " +
                      (getTok().is(AsmToken::EndOfStatement)
                           ? std::string("in directive")
                           : getTok().getString().str()));
    if (getTok().isNot(AsmToken::Colon)) {
      if (getTok().is(AsmToken::EndOfStatement))
        return TokError("A2008:syntax error : in directive");
      // (ML64.EXE names the token there, ML.EXE the name.)
      return is64Bit()
                 ? TokError("A2008:syntax error : " + getTok().getString())
                 : Error(NameLoc, "A2008:syntax error : " + Name);
    }
    Lex();

    // The type, or a size.
    const SMLoc TypeLoc = getTok().getLoc();
    AsmTypeInfo Type;
    int64_t Size = 0;
    if (getTok().is(AsmToken::Identifier)) {
      const StringRef TypeName = getTok().getString();
      if (isMasmCodeType(TypeName))
        return TokError("A2104:invalid type for a data declaration");
      if (!lookUpType(TypeName, Type)) {
        Size = Type.Size;
        Lex();
      } else {
        const MCSymbol *Sym = getContext().lookupSymbol(TypeName);
        if (!Sym || (Sym->isUndefined() && !Sym->isVariable())) {
          printError(TypeLoc, "A2006:undefined symbol : " + TypeName);
          eatToEndOfStatement();
          return Error(TypeLoc, "A2090:positive value expected");
        }
      }
    }
    if (!Size) {
      if (parseAbsoluteExpression(Size))
        return true;
      if (Size <= 0)
        return Error(TypeLoc, "A2090:positive value expected");
      Type = AsmTypeInfo();
      Type.Size = Type.ElementSize = Size;
    }
    int64_t Count = 1;
    if (parseOptionalToken(AsmToken::Colon)) {
      const SMLoc CountLoc = getTok().getLoc();
      if (parseAbsoluteExpression(Count))
        return true;
      if (getTok().is(AsmToken::Colon)) {
        printError(getTok().getLoc(),
                   "A2096:segment, group, or segment register expected");
        eatToEndOfStatement();
        return Error(CountLoc, "A2090:positive value expected");
      }
      if (Count <= 0)
        return Error(CountLoc, "A2090:positive value expected");
    }

    auto *Sym = static_cast<MCSymbolCOFF *>(getContext().parseSymbol(Name));
    if (Sym->isDefined() || Sym->isVariable())
      return Error(NameLoc, "A2005:symbol redefinition : " + Name);
    if (checkReservedName(Name, NameLoc))
      return true;
    Type.Length = Count;
    Type.Size = Type.ElementSize * Count;
    KnownType.try_emplace(Name.lower(), Type);
    decorateName(Sym, Name, Lang.value_or(Language));
    getStreamer().emitCommonSymbol(Sym, Type.Size, Align(1));
    return false;
  };
  return parseMany(parseOp);
}

/// parseDirectiveComm
///  ::= ( .comm | .lcomm ) identifier , size_expression [ , align_expression ]
bool MasmParser::parseDirectiveComm(bool IsLocal) {
  if (checkForValidSection())
    return true;

  SMLoc IDLoc = getLexer().getLoc();
  MCSymbol *Sym;
  if (parseSymbol(Sym))
    return TokError("expected identifier in directive");

  if (getLexer().isNot(AsmToken::Comma))
    return TokError("unexpected token in directive");
  Lex();

  int64_t Size;
  SMLoc SizeLoc = getLexer().getLoc();
  if (parseAbsoluteExpression(Size))
    return true;

  int64_t Pow2Alignment = 0;
  SMLoc Pow2AlignmentLoc;
  if (getLexer().is(AsmToken::Comma)) {
    Lex();
    Pow2AlignmentLoc = getLexer().getLoc();
    if (parseAbsoluteExpression(Pow2Alignment))
      return true;

    LCOMM::LCOMMType LCOMM = Lexer.getMAI().getLCOMMDirectiveAlignmentType();
    if (IsLocal && LCOMM == LCOMM::NoAlignment)
      return Error(Pow2AlignmentLoc, "alignment not supported on this target");

    // If this target takes alignments in bytes (not log) validate and convert.
    if ((!IsLocal && Lexer.getMAI().getCOMMDirectiveAlignmentIsInBytes()) ||
        (IsLocal && LCOMM == LCOMM::ByteAlignment)) {
      if (!isPowerOf2_64(Pow2Alignment))
        return Error(Pow2AlignmentLoc, "alignment must be a power of 2");
      Pow2Alignment = Log2_64(Pow2Alignment);
    }
  }

  if (parseEOL())
    return true;

  // NOTE: a size of zero for a .comm should create a undefined symbol
  // but a size of .lcomm creates a bss symbol of size zero.
  if (Size < 0)
    return Error(SizeLoc, "invalid '.comm' or '.lcomm' directive size, can't "
                          "be less than zero");

  // NOTE: The alignment in the directive is a power of 2 value, the assembler
  // may internally end up wanting an alignment in bytes.
  // FIXME: Diagnose overflow.
  if (Pow2Alignment < 0)
    return Error(Pow2AlignmentLoc, "invalid '.comm' or '.lcomm' directive "
                                   "alignment, can't be less than zero");

  Sym->redefineIfPossible();
  if (!Sym->isUndefined())
    return Error(IDLoc, "invalid symbol redefinition");

  // Create the Symbol as a common or local common with Size and Pow2Alignment.
  if (IsLocal) {
    getStreamer().emitLocalCommonSymbol(Sym, Size,
                                        Align(1ULL << Pow2Alignment));
    return false;
  }

  getStreamer().emitCommonSymbol(Sym, Size, Align(1ULL << Pow2Alignment));
  return false;
}

/// parseDirectiveComment
///  ::= comment delimiter [[text]]
///              [[text]]
///              [[text]] delimiter [[text]]
bool MasmParser::parseDirectiveComment(SMLoc DirectiveLoc) {
  if (getTok().is(AsmToken::EndOfStatement) || getTok().is(AsmToken::Eof))
    return Error(DirectiveLoc, "A2110:COMMENT delimiter expected");
  std::string Line = parseStringTo(AsmToken::EndOfStatement);
  // The blanks after the directive are gone; the delimiter is one character.
  const char Delimiter = Line.front();
  // A delimiter in the rest of the directive's line ends the comment there.
  if (!StringRef(Line).drop_front().contains(Delimiter))
    do {
      if (getTok().is(AsmToken::Eof))
        return Error(getMasmLastLineLoc(SrcMgr),
                     "A2088:END directive required at end of file");
      Lex();  // eat end of statement
      Line = parseStringTo(AsmToken::EndOfStatement);
    } while (!StringRef(Line).contains(Delimiter));
  if (PreprocessedLine)
    PreprocessedEnd = getTok().getLoc().getPointer();
  return parseEOL();
}

/// parseDirectiveInclude
///  ::= include <filename>
///    | include filename
bool MasmParser::parseDirectiveInclude() {
  // Allow the strings to have escaped octal character sequence.
  std::string Filename;
  SMLoc IncludeLoc = getTok().getLoc();

  if (parseAngleBracketString(Filename))
    Filename = parseStringTo(AsmToken::EndOfStatement);
  if (check(Filename.empty(), "missing filename in 'include' directive") ||
      check(getTok().isNot(AsmToken::EndOfStatement),
            "unexpected token in 'include' directive") ||
      // Attempt to switch the lexer to the included file before consuming the
      // end of statement to avoid losing it when we switch.
      check(enterIncludeFile(Filename), IncludeLoc,
            "Could not find include file '" + Filename + "'"))
    return true;

  return false;
}

/// parseDirectiveIf
/// ::= .if{,eq,ge,gt,le,lt,ne} expression
bool MasmParser::parseDirectiveIf(SMLoc DirectiveLoc, DirectiveKind DirKind) {
  TheCondStack.push_back(TheCondState);
  TheCondState.TheCond = AsmCond::IfCond;
  if (TheCondState.Ignore) {
    eatToEndOfStatement();
  } else {
    int64_t ExprValue;
    const SMLoc ExprLoc = getTok().getLoc();
    ForwardConstantName.clear();
    if (parseAbsoluteExpression(ExprValue) || parseEOL())
      return true;
    if (!ForwardConstantName.empty())
      return Error(ExprLoc, "A2006:undefined symbol : " + ForwardConstantName);

    switch (DirKind) {
    default:
      llvm_unreachable("unsupported directive");
    case DK_IF:
      break;
    case DK_IFE:
      ExprValue = ExprValue == 0;
      break;
    }

    TheCondState.CondMet = ExprValue;
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveIfb
/// ::= .ifb textitem
bool MasmParser::parseDirectiveIfb(SMLoc DirectiveLoc, bool ExpectBlank) {
  TheCondStack.push_back(TheCondState);
  TheCondState.TheCond = AsmCond::IfCond;

  if (TheCondState.Ignore) {
    eatToEndOfStatement();
  } else {
    std::string Str;
    if (parseTextItem(Str))
      return TokError("expected text item parameter for 'ifb' directive");

    if (parseEOL())
      return true;

    TheCondState.CondMet = ExpectBlank == Str.empty();
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveIfidn
///   ::= ifidn textitem, textitem
bool MasmParser::parseDirectiveIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                                     bool CaseInsensitive) {
  // Inside a skipped conditional block the operands are not evaluated (and
  // need not be valid), as for the other if* directives.
  if (TheCondState.Ignore) {
    TheCondStack.push_back(TheCondState);
    TheCondState.TheCond = AsmCond::IfCond;
    eatToEndOfStatement();
    return false;
  }

  std::string String1, String2;

  if (parseTextItem(String1)) {
    if (ExpectEqual)
      return TokError("expected text item parameter for 'ifidn' directive");
    return TokError("expected text item parameter for 'ifdif' directive");
  }

  if (Lexer.isNot(AsmToken::Comma)) {
    if (ExpectEqual)
      return TokError(
          "expected comma after first string for 'ifidn' directive");
    return TokError("expected comma after first string for 'ifdif' directive");
  }
  Lex(DoNotExpandMacros);

  if (parseTextItem(String2)) {
    if (ExpectEqual)
      return TokError("expected text item parameter for 'ifidn' directive");
    return TokError("expected text item parameter for 'ifdif' directive");
  }

  TheCondStack.push_back(TheCondState);
  TheCondState.TheCond = AsmCond::IfCond;
  if (CaseInsensitive)
    TheCondState.CondMet =
        ExpectEqual == (StringRef(String1).equals_insensitive(String2));
  else
    TheCondState.CondMet = ExpectEqual == (String1 == String2);
  TheCondState.Ignore = !TheCondState.CondMet;

  return false;
}

/// parseDirectiveIfdef
/// ::= ifdef symbol
///   | ifdef variable
bool MasmParser::parseDirectiveIfdef(SMLoc DirectiveLoc, bool expect_defined) {
  TheCondStack.push_back(TheCondState);
  TheCondState.TheCond = AsmCond::IfCond;

  if (TheCondState.Ignore) {
    eatToEndOfStatement();
  } else {
    bool is_defined = false;
    MCRegister Reg;
    SMLoc StartLoc, EndLoc;
    is_defined =
        getTargetParser().tryParseRegister(Reg, StartLoc, EndLoc).isSuccess();
    if (!is_defined) {
      StringRef Name;
      if (check(parseIdentifier(Name), "expected identifier after 'ifdef'") ||
          parseEOL())
        return true;

      if (BuiltinSymbolMap.contains(Name.lower())) {
        is_defined = true;
      } else if (Variables.contains(Name.lower())) {
        is_defined = true;
      } else {
        is_defined = isNameTaken(Name);
      }
    }

    TheCondState.CondMet = (is_defined == expect_defined);
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveElseIf
/// ::= elseif expression
bool MasmParser::parseDirectiveElseIf(SMLoc DirectiveLoc,
                                      DirectiveKind DirKind) {
  if (TheCondState.TheCond != AsmCond::IfCond &&
      TheCondState.TheCond != AsmCond::ElseIfCond)
    return Error(DirectiveLoc, "Encountered a .elseif that doesn't follow an"
                               " .if or  an .elseif");
  TheCondState.TheCond = AsmCond::ElseIfCond;

  bool LastIgnoreState = false;
  if (!TheCondStack.empty())
    LastIgnoreState = TheCondStack.back().Ignore;
  if (LastIgnoreState || TheCondState.CondMet) {
    TheCondState.Ignore = true;
    eatToEndOfStatement();
  } else {
    int64_t ExprValue;
    if (parseAbsoluteExpression(ExprValue))
      return true;

    if (parseEOL())
      return true;

    switch (DirKind) {
    default:
      llvm_unreachable("unsupported directive");
    case DK_ELSEIF:
      break;
    case DK_ELSEIFE:
      ExprValue = ExprValue == 0;
      break;
    }

    TheCondState.CondMet = ExprValue;
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveElseIfb
/// ::= elseifb textitem
bool MasmParser::parseDirectiveElseIfb(SMLoc DirectiveLoc, bool ExpectBlank) {
  if (TheCondState.TheCond != AsmCond::IfCond &&
      TheCondState.TheCond != AsmCond::ElseIfCond)
    return Error(DirectiveLoc, "Encountered an elseif that doesn't follow an"
                               " if or an elseif");
  TheCondState.TheCond = AsmCond::ElseIfCond;

  bool LastIgnoreState = false;
  if (!TheCondStack.empty())
    LastIgnoreState = TheCondStack.back().Ignore;
  if (LastIgnoreState || TheCondState.CondMet) {
    TheCondState.Ignore = true;
    eatToEndOfStatement();
  } else {
    std::string Str;
    if (parseTextItem(Str)) {
      if (ExpectBlank)
        return TokError("expected text item parameter for 'elseifb' directive");
      return TokError("expected text item parameter for 'elseifnb' directive");
    }

    if (parseEOL())
      return true;

    TheCondState.CondMet = ExpectBlank == Str.empty();
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveElseIfdef
/// ::= elseifdef symbol
///   | elseifdef variable
bool MasmParser::parseDirectiveElseIfdef(SMLoc DirectiveLoc,
                                         bool expect_defined) {
  if (TheCondState.TheCond != AsmCond::IfCond &&
      TheCondState.TheCond != AsmCond::ElseIfCond)
    return Error(DirectiveLoc, "Encountered an elseif that doesn't follow an"
                               " if or an elseif");
  TheCondState.TheCond = AsmCond::ElseIfCond;

  bool LastIgnoreState = false;
  if (!TheCondStack.empty())
    LastIgnoreState = TheCondStack.back().Ignore;
  if (LastIgnoreState || TheCondState.CondMet) {
    TheCondState.Ignore = true;
    eatToEndOfStatement();
  } else {
    bool is_defined = false;
    MCRegister Reg;
    SMLoc StartLoc, EndLoc;
    is_defined =
        getTargetParser().tryParseRegister(Reg, StartLoc, EndLoc).isSuccess();
    if (!is_defined) {
      StringRef Name;
      if (check(parseIdentifier(Name),
                "expected identifier after 'elseifdef'") ||
          parseEOL())
        return true;

      if (BuiltinSymbolMap.contains(Name.lower())) {
        is_defined = true;
      } else if (Variables.contains(Name.lower())) {
        is_defined = true;
      } else {
        is_defined = isNameTaken(Name);
      }
    }

    TheCondState.CondMet = (is_defined == expect_defined);
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveElseIfidn
/// ::= elseifidn textitem, textitem
bool MasmParser::parseDirectiveElseIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                                         bool CaseInsensitive) {
  if (TheCondState.TheCond != AsmCond::IfCond &&
      TheCondState.TheCond != AsmCond::ElseIfCond)
    return Error(DirectiveLoc, "Encountered an elseif that doesn't follow an"
                               " if or an elseif");
  TheCondState.TheCond = AsmCond::ElseIfCond;

  bool LastIgnoreState = false;
  if (!TheCondStack.empty())
    LastIgnoreState = TheCondStack.back().Ignore;
  if (LastIgnoreState || TheCondState.CondMet) {
    TheCondState.Ignore = true;
    eatToEndOfStatement();
  } else {
    std::string String1, String2;

    if (parseTextItem(String1)) {
      if (ExpectEqual)
        return TokError(
            "expected text item parameter for 'elseifidn' directive");
      return TokError("expected text item parameter for 'elseifdif' directive");
    }

    if (Lexer.isNot(AsmToken::Comma)) {
      if (ExpectEqual)
        return TokError(
            "expected comma after first string for 'elseifidn' directive");
      return TokError(
          "expected comma after first string for 'elseifdif' directive");
    }
    Lex(DoNotExpandMacros);

    if (parseTextItem(String2)) {
      if (ExpectEqual)
        return TokError(
            "expected text item parameter for 'elseifidn' directive");
      return TokError("expected text item parameter for 'elseifdif' directive");
    }

    if (CaseInsensitive)
      TheCondState.CondMet =
          ExpectEqual == (StringRef(String1).equals_insensitive(String2));
    else
      TheCondState.CondMet = ExpectEqual == (String1 == String2);
    TheCondState.Ignore = !TheCondState.CondMet;
  }

  return false;
}

/// parseDirectiveElse
/// ::= else
bool MasmParser::parseDirectiveElse(SMLoc DirectiveLoc) {
  if (parseEOL())
    return true;

  if (TheCondState.TheCond != AsmCond::IfCond &&
      TheCondState.TheCond != AsmCond::ElseIfCond)
    return Error(DirectiveLoc, "Encountered an else that doesn't follow an if"
                               " or an elseif");
  TheCondState.TheCond = AsmCond::ElseCond;
  bool LastIgnoreState = false;
  if (!TheCondStack.empty())
    LastIgnoreState = TheCondStack.back().Ignore;
  if (LastIgnoreState || TheCondState.CondMet)
    TheCondState.Ignore = true;
  else
    TheCondState.Ignore = false;

  return false;
}

/// parseDirectiveEnd
/// ::= end
bool MasmParser::parseDirectiveEnd(SMLoc DirectiveLoc) {
  if (parseEOL())
    return true;
  // ML.EXE: an IF, a STRUCT or a procedure that is still open (unless it
  // stopped already).
  if (ActiveMacros.empty() && !TheCondStack.empty() && !SawFatalError)
    printError(DirectiveLoc, "A1010:unmatched block nesting : if-else");
  if (!StructInProgress.empty() && !SawFatalError) {
    printError(DirectiveLoc,
               "A2037:statement not allowed inside structure definition");
    printError(DirectiveLoc, "A2088:END directive required at end of file");
    if (StructInProgress.size() == 1) {
      printError(DirectiveLoc, "A1010:unmatched block nesting");
    } else {
      printError(DirectiveLoc, "A2008:syntax error");
      printError(DirectiveLoc, "A1010:unmatched block nesting : " +
                                   StructInProgress.front().Name);
    }
  }
  if (!OpenProcs.empty() && !SawFatalError)
    printError(DirectiveLoc,
               "A1010:unmatched block nesting : " + OpenProcs.back().Name);

  while (Lexer.isNot(AsmToken::Eof))
    Lexer.Lex();

  return false;
}

/// parseDirectiveError
///   ::= .err [message]
bool MasmParser::parseDirectiveError(SMLoc DirectiveLoc) {
  if (!TheCondStack.empty()) {
    if (TheCondStack.back().Ignore) {
      eatToEndOfStatement();
      return false;
    }
  }

  std::string Message = ".err directive invoked in source file";
  if (Lexer.isNot(AsmToken::EndOfStatement))
    Message = parseStringTo(AsmToken::EndOfStatement);
  Lex();

  return Error(DirectiveLoc, Message);
}

/// parseDirectiveErrorIfb
///   ::= .errb textitem[, message]
bool MasmParser::parseDirectiveErrorIfb(SMLoc DirectiveLoc, bool ExpectBlank) {
  if (!TheCondStack.empty()) {
    if (TheCondStack.back().Ignore) {
      eatToEndOfStatement();
      return false;
    }
  }

  std::string Text;
  if (parseTextItem(Text))
    return Error(getTok().getLoc(), "missing text item in '.errb' directive");

  std::string Message = ".errb directive invoked in source file";
  if (Lexer.isNot(AsmToken::EndOfStatement)) {
    if (parseToken(AsmToken::Comma))
      return addErrorSuffix(" in '.errb' directive");
    Message = parseStringTo(AsmToken::EndOfStatement);
  }
  Lex();

  if (Text.empty() == ExpectBlank)
    return Error(DirectiveLoc, Message);
  return false;
}

/// parseDirectiveErrorIfdef
///   ::= .errdef name[, message]
bool MasmParser::parseDirectiveErrorIfdef(SMLoc DirectiveLoc,
                                          bool ExpectDefined) {
  if (!TheCondStack.empty()) {
    if (TheCondStack.back().Ignore) {
      eatToEndOfStatement();
      return false;
    }
  }

  bool IsDefined = false;
  MCRegister Reg;
  SMLoc StartLoc, EndLoc;
  IsDefined =
      getTargetParser().tryParseRegister(Reg, StartLoc, EndLoc).isSuccess();
  if (!IsDefined) {
    StringRef Name;
    if (check(parseIdentifier(Name), "expected identifier after '.errdef'"))
      return true;

    if (BuiltinSymbolMap.contains(Name.lower())) {
      IsDefined = true;
    } else if (Variables.contains(Name.lower())) {
      IsDefined = true;
    } else {
      IsDefined = isNameTaken(Name);
    }
  }

  std::string Message = ".errdef directive invoked in source file";
  if (Lexer.isNot(AsmToken::EndOfStatement)) {
    if (parseToken(AsmToken::Comma))
      return addErrorSuffix(" in '.errdef' directive");
    Message = parseStringTo(AsmToken::EndOfStatement);
  }
  Lex();

  if (IsDefined == ExpectDefined)
    return Error(DirectiveLoc, Message);
  return false;
}

/// parseDirectiveErrorIfidn
///   ::= .erridn textitem, textitem[, message]
bool MasmParser::parseDirectiveErrorIfidn(SMLoc DirectiveLoc, bool ExpectEqual,
                                          bool CaseInsensitive) {
  if (!TheCondStack.empty()) {
    if (TheCondStack.back().Ignore) {
      eatToEndOfStatement();
      return false;
    }
  }

  std::string String1, String2;

  if (parseTextItem(String1)) {
    if (ExpectEqual)
      return TokError("expected string parameter for '.erridn' directive");
    return TokError("expected string parameter for '.errdif' directive");
  }

  if (Lexer.isNot(AsmToken::Comma)) {
    if (ExpectEqual)
      return TokError(
          "expected comma after first string for '.erridn' directive");
    return TokError(
        "expected comma after first string for '.errdif' directive");
  }
  Lex(DoNotExpandMacros);

  if (parseTextItem(String2)) {
    if (ExpectEqual)
      return TokError("expected string parameter for '.erridn' directive");
    return TokError("expected string parameter for '.errdif' directive");
  }

  std::string Message;
  if (ExpectEqual)
    Message = ".erridn directive invoked in source file";
  else
    Message = ".errdif directive invoked in source file";
  if (Lexer.isNot(AsmToken::EndOfStatement)) {
    if (parseToken(AsmToken::Comma))
      return addErrorSuffix(" in '.erridn' directive");
    Message = parseStringTo(AsmToken::EndOfStatement);
  }
  Lex();

  if (CaseInsensitive)
    TheCondState.CondMet =
        ExpectEqual == (StringRef(String1).equals_insensitive(String2));
  else
    TheCondState.CondMet = ExpectEqual == (String1 == String2);
  TheCondState.Ignore = !TheCondState.CondMet;

  if ((CaseInsensitive &&
       ExpectEqual == StringRef(String1).equals_insensitive(String2)) ||
      (ExpectEqual == (String1 == String2)))
    return Error(DirectiveLoc, Message);
  return false;
}

/// parseDirectiveErrorIfe
///   ::= .erre expression[, message]
bool MasmParser::parseDirectiveErrorIfe(SMLoc DirectiveLoc, bool ExpectZero) {
  if (!TheCondStack.empty()) {
    if (TheCondStack.back().Ignore) {
      eatToEndOfStatement();
      return false;
    }
  }

  int64_t ExprValue;
  if (parseAbsoluteExpression(ExprValue))
    return addErrorSuffix(" in '.erre' directive");

  std::string Message = ".erre directive invoked in source file";
  if (Lexer.isNot(AsmToken::EndOfStatement)) {
    if (parseToken(AsmToken::Comma))
      return addErrorSuffix(" in '.erre' directive");
    Message = parseStringTo(AsmToken::EndOfStatement);
  }
  Lex();

  if ((ExprValue == 0) == ExpectZero)
    return Error(DirectiveLoc, Message);
  return false;
}

/// parseDirectiveEndIf
/// ::= .endif
bool MasmParser::parseDirectiveEndIf(SMLoc DirectiveLoc) {
  if (parseEOL())
    return true;

  if ((TheCondState.TheCond == AsmCond::NoCond) || TheCondStack.empty())
    return Error(DirectiveLoc, "Encountered a .endif that doesn't follow "
                               "an .if or .else");
  if (!TheCondStack.empty()) {
    TheCondState = TheCondStack.back();
    TheCondStack.pop_back();
  }

  return false;
}

void MasmParser::initializeDirectiveKindMap() {
  DirectiveKindMap["="] = DK_ASSIGN;
  DirectiveKindMap["equ"] = DK_EQU;
  DirectiveKindMap["textequ"] = DK_TEXTEQU;
  DirectiveKindMap["catstr"] = DK_TEXTEQU;
  DirectiveKindMap["substr"] = DK_SUBSTR;
  DirectiveKindMap["sizestr"] = DK_SIZESTR;
  DirectiveKindMap["instr"] = DK_INSTR;
  // DirectiveKindMap[".ascii"] = DK_ASCII;
  // DirectiveKindMap[".asciz"] = DK_ASCIZ;
  // DirectiveKindMap[".string"] = DK_STRING;
  DirectiveKindMap["byte"] = DK_BYTE;
  DirectiveKindMap["sbyte"] = DK_SBYTE;
  DirectiveKindMap["word"] = DK_WORD;
  DirectiveKindMap["sword"] = DK_SWORD;
  DirectiveKindMap["dword"] = DK_DWORD;
  DirectiveKindMap["sdword"] = DK_SDWORD;
  DirectiveKindMap["fword"] = DK_FWORD;
  DirectiveKindMap["qword"] = DK_QWORD;
  DirectiveKindMap["sqword"] = DK_SQWORD;
  DirectiveKindMap["real4"] = DK_REAL4;
  DirectiveKindMap["real8"] = DK_REAL8;
  DirectiveKindMap["real10"] = DK_REAL10;
  DirectiveKindMap["align"] = DK_ALIGN;
  DirectiveKindMap["even"] = DK_EVEN;
  DirectiveKindMap["org"] = DK_ORG;
  DirectiveKindMap["extern"] = DK_EXTERN;
  DirectiveKindMap["extrn"] = DK_EXTERN;
  DirectiveKindMap["externdef"] = DK_EXTERNDEF;
  DirectiveKindMap["public"] = DK_PUBLIC;
  DirectiveKindMap["local"] = DK_LOCAL;
  DirectiveKindMap["comm"] = DK_COMM;
  DirectiveKindMap[".safeseh"] = DK_SAFESEH;
  DirectiveKindMap["comment"] = DK_COMMENT;
  DirectiveKindMap["include"] = DK_INCLUDE;
  DirectiveKindMap["repeat"] = DK_REPEAT;
  DirectiveKindMap["rept"] = DK_REPEAT;
  DirectiveKindMap["while"] = DK_WHILE;
  DirectiveKindMap["for"] = DK_FOR;
  DirectiveKindMap["irp"] = DK_FOR;
  DirectiveKindMap["forc"] = DK_FORC;
  DirectiveKindMap["irpc"] = DK_FORC;
  DirectiveKindMap["if"] = DK_IF;
  DirectiveKindMap["ife"] = DK_IFE;
  DirectiveKindMap["ifb"] = DK_IFB;
  DirectiveKindMap["ifnb"] = DK_IFNB;
  DirectiveKindMap["ifdef"] = DK_IFDEF;
  DirectiveKindMap["ifndef"] = DK_IFNDEF;
  DirectiveKindMap["ifdif"] = DK_IFDIF;
  DirectiveKindMap["ifdifi"] = DK_IFDIFI;
  DirectiveKindMap["ifidn"] = DK_IFIDN;
  DirectiveKindMap["ifidni"] = DK_IFIDNI;
  DirectiveKindMap["elseif"] = DK_ELSEIF;
  DirectiveKindMap["elseifdef"] = DK_ELSEIFDEF;
  DirectiveKindMap["elseifndef"] = DK_ELSEIFNDEF;
  DirectiveKindMap["elseifdif"] = DK_ELSEIFDIF;
  DirectiveKindMap["elseifidn"] = DK_ELSEIFIDN;
  DirectiveKindMap["else"] = DK_ELSE;
  DirectiveKindMap["end"] = DK_END;
  DirectiveKindMap["endif"] = DK_ENDIF;
  // DirectiveKindMap[".file"] = DK_FILE;
  // DirectiveKindMap[".line"] = DK_LINE;
  // DirectiveKindMap[".loc"] = DK_LOC;
  // DirectiveKindMap[".stabs"] = DK_STABS;
  // DirectiveKindMap[".cv_file"] = DK_CV_FILE;
  // DirectiveKindMap[".cv_func_id"] = DK_CV_FUNC_ID;
  // DirectiveKindMap[".cv_loc"] = DK_CV_LOC;
  // DirectiveKindMap[".cv_linetable"] = DK_CV_LINETABLE;
  // DirectiveKindMap[".cv_inline_linetable"] = DK_CV_INLINE_LINETABLE;
  // DirectiveKindMap[".cv_inline_site_id"] = DK_CV_INLINE_SITE_ID;
  // DirectiveKindMap[".cv_def_range"] = DK_CV_DEF_RANGE;
  // DirectiveKindMap[".cv_string"] = DK_CV_STRING;
  // DirectiveKindMap[".cv_stringtable"] = DK_CV_STRINGTABLE;
  // DirectiveKindMap[".cv_filechecksums"] = DK_CV_FILECHECKSUMS;
  // DirectiveKindMap[".cv_filechecksumoffset"] = DK_CV_FILECHECKSUM_OFFSET;
  // DirectiveKindMap[".cv_fpo_data"] = DK_CV_FPO_DATA;
  // DirectiveKindMap[".cfi_sections"] = DK_CFI_SECTIONS;
  // DirectiveKindMap[".cfi_startproc"] = DK_CFI_STARTPROC;
  // DirectiveKindMap[".cfi_endproc"] = DK_CFI_ENDPROC;
  // DirectiveKindMap[".cfi_def_cfa"] = DK_CFI_DEF_CFA;
  // DirectiveKindMap[".cfi_def_cfa_offset"] = DK_CFI_DEF_CFA_OFFSET;
  // DirectiveKindMap[".cfi_adjust_cfa_offset"] = DK_CFI_ADJUST_CFA_OFFSET;
  // DirectiveKindMap[".cfi_def_cfa_register"] = DK_CFI_DEF_CFA_REGISTER;
  // DirectiveKindMap[".cfi_offset"] = DK_CFI_OFFSET;
  // DirectiveKindMap[".cfi_rel_offset"] = DK_CFI_REL_OFFSET;
  // DirectiveKindMap[".cfi_llvm_register_pair"] = DK_CFI_LLVM_REGISTER_PAIR;
  // DirectiveKindMap[".cfi_llvm_vector_registers"] =
  //   DK_CFI_LLVM_VECTOR_REGISTERS;
  // DirectiveKindMap[".cfi_llvm_vector_offset"] = DK_CFI_LLVM_VECTOR_OFFSET;
  // DirectiveKindMap[".cfi_personality"] = DK_CFI_PERSONALITY;
  // DirectiveKindMap[".cfi_lsda"] = DK_CFI_LSDA;
  // DirectiveKindMap[".cfi_remember_state"] = DK_CFI_REMEMBER_STATE;
  // DirectiveKindMap[".cfi_restore_state"] = DK_CFI_RESTORE_STATE;
  // DirectiveKindMap[".cfi_same_value"] = DK_CFI_SAME_VALUE;
  // DirectiveKindMap[".cfi_restore"] = DK_CFI_RESTORE;
  // DirectiveKindMap[".cfi_escape"] = DK_CFI_ESCAPE;
  // DirectiveKindMap[".cfi_return_column"] = DK_CFI_RETURN_COLUMN;
  // DirectiveKindMap[".cfi_signal_frame"] = DK_CFI_SIGNAL_FRAME;
  // DirectiveKindMap[".cfi_undefined"] = DK_CFI_UNDEFINED;
  // DirectiveKindMap[".cfi_register"] = DK_CFI_REGISTER;
  // DirectiveKindMap[".cfi_window_save"] = DK_CFI_WINDOW_SAVE;
  // DirectiveKindMap[".cfi_b_key_frame"] = DK_CFI_B_KEY_FRAME;
  // DirectiveKindMap[".cfi_val_offset"] = DK_CFI_VAL_OFFSET;
  DirectiveKindMap["macro"] = DK_MACRO;
  DirectiveKindMap["exitm"] = DK_EXITM;
  DirectiveKindMap["endm"] = DK_ENDM;
  DirectiveKindMap["purge"] = DK_PURGE;
  DirectiveKindMap[".err"] = DK_ERR;
  DirectiveKindMap[".errb"] = DK_ERRB;
  DirectiveKindMap[".errnb"] = DK_ERRNB;
  DirectiveKindMap[".errdef"] = DK_ERRDEF;
  DirectiveKindMap[".errndef"] = DK_ERRNDEF;
  DirectiveKindMap[".errdif"] = DK_ERRDIF;
  DirectiveKindMap[".errdifi"] = DK_ERRDIFI;
  DirectiveKindMap[".erridn"] = DK_ERRIDN;
  DirectiveKindMap[".erridni"] = DK_ERRIDNI;
  DirectiveKindMap[".erre"] = DK_ERRE;
  DirectiveKindMap[".errnz"] = DK_ERRNZ;
  DirectiveKindMap[".pushframe"] = DK_PUSHFRAME;
  DirectiveKindMap[".pushreg"] = DK_PUSHREG;
  DirectiveKindMap[".push2reg"] = DK_PUSH2REGS;
  DirectiveKindMap[".pop2reg"] = DK_PUSH2REGS;
  DirectiveKindMap[".popreg"] = DK_PUSHREG;
  DirectiveKindMap[".savereg"] = DK_SAVEREG;
  DirectiveKindMap[".restorereg"] = DK_SAVEREG;
  DirectiveKindMap[".savexmm128"] = DK_SAVEXMM128;
  DirectiveKindMap[".restorexmm128"] = DK_SAVEXMM128;
  DirectiveKindMap[".setframe"] = DK_SETFRAME;
  DirectiveKindMap[".unsetframe"] = DK_SETFRAME;
  DirectiveKindMap[".radix"] = DK_RADIX;
  DirectiveKindMap["db"] = DK_DB;
  DirectiveKindMap["dd"] = DK_DD;
  DirectiveKindMap["df"] = DK_DF;
  DirectiveKindMap["dq"] = DK_DQ;
  DirectiveKindMap["dw"] = DK_DW;
  DirectiveKindMap["echo"] = DK_ECHO;
  DirectiveKindMap["struc"] = DK_STRUCT;
  DirectiveKindMap["struct"] = DK_STRUCT;
  DirectiveKindMap["union"] = DK_UNION;
  DirectiveKindMap["ends"] = DK_ENDS;
}

bool MasmParser::isMacroLikeDirective() {
  if (getLexer().is(AsmToken::Identifier)) {
    bool IsMacroLike = StringSwitch<bool>(getTok().getIdentifier())
                           .CasesLower({"repeat", "rept"}, true)
                           .CaseLower("while", true)
                           .CasesLower({"for", "irp"}, true)
                           .CasesLower({"forc", "irpc"}, true)
                           .Default(false);
    if (IsMacroLike)
      return true;
  }
  if (peekTok().is(AsmToken::Identifier) &&
      peekTok().getIdentifier().equals_insensitive("macro"))
    return true;

  return false;
}

MCAsmMacro *MasmParser::parseMacroLikeBody(SMLoc DirectiveLoc) {
  AsmToken EndToken, StartToken = getTok();

  unsigned NestLevel = 0;
  while (true) {
    // Check whether we have reached the end of the file.
    if (getLexer().is(AsmToken::Eof)) {
      printError(getMasmLastLineLoc(SrcMgr), "A1008:unmatched macro nesting");
      return nullptr;
    }

    if (isMacroLikeDirective())
      ++NestLevel;

    // Otherwise, check whether we have reached the endm.
    if (Lexer.is(AsmToken::Identifier) &&
        getTok().getIdentifier().equals_insensitive("endm")) {
      if (NestLevel == 0) {
        EndToken = getTok();
        Lex();
        if (Lexer.isNot(AsmToken::EndOfStatement)) {
          printError(getTok().getLoc(), "unexpected token in 'endm' directive");
          return nullptr;
        }
        break;
      }
      --NestLevel;
    }

    // Otherwise, go to the next line.
    eatToEndOfLine();
  }

  const char *BodyStart = masmEpBodyStart(StartToken);
  const char *BodyEnd = masmEpBodyEnd(EndToken, StringRef(
      BodyStart, EndToken.getLoc().getPointer() - BodyStart));
  StringRef Body = StringRef(BodyStart, BodyEnd - BodyStart);

  // We Are Anonymous.
  MacroLikeBodies.emplace_back(StringRef(), Body, MCAsmMacroParameters());
  return &MacroLikeBodies.back();
}

/// ML-ECHO: true when a quote of \p Line has no partner, so the lexer would run past the line.
static bool hasOpenQuote(StringRef Line) {
  char Quote = 0;
  for (char C : Line) {
    if (Quote) {
      if (C == Quote)
        Quote = 0;
    } else if (C == ';') {
      break;
    } else if (C == '"' || C == '\'') {
      Quote = C;
    }
  }
  return Quote != 0;
}

bool MasmParser::expandStatement(SMLoc Loc) {
  std::string Body;
  const char *BodyPos = getTok().getLoc().getPointer();
  if (hasOpenQuote(getRestOfLine(BodyPos))) {
    // %ECHO it's
    Body = StringRef(takeRestOfLine(BodyPos)).split(';').first.rtrim().str();
    Lexer.Lex();
  } else {
    Body = parseStringTo(AsmToken::EndOfStatement);
  }
  SMLoc EndLoc = getTok().getLoc();

  MCAsmMacroParameters Parameters;
  MCAsmMacroArguments Arguments;

  StringMap<std::string> BuiltinValues;
  for (const auto &S : BuiltinSymbolMap) {
    const BuiltinSymbol &Sym = S.getValue();
    if (std::optional<std::string> Text = evaluateBuiltinTextMacro(Sym, Loc)) {
      BuiltinValues[S.getKey().lower()] = std::move(*Text);
    }
  }
  for (const auto &B : BuiltinValues) {
    MCAsmMacroParameter P;
    MCAsmMacroArgument A;
    P.Name = B.getKey();
    P.Required = true;
    A.push_back(AsmToken(AsmToken::String, B.getValue()));

    Parameters.push_back(std::move(P));
    Arguments.push_back(std::move(A));
  }

  for (const auto &V : Variables) {
    const Variable &Var = V.getValue();
    if (Var.IsText) {
      MCAsmMacroParameter P;
      MCAsmMacroArgument A;
      P.Name = Var.Name;
      P.Required = true;
      A.push_back(AsmToken(AsmToken::String, Var.TextValue));

      Parameters.push_back(std::move(P));
      Arguments.push_back(std::move(A));
    }
  }
  MacroLikeBodies.emplace_back(StringRef(), Body, Parameters);
  MCAsmMacro M = MacroLikeBodies.back();

  // Expand the statement in a new buffer.
  SmallString<80> Buf;
  raw_svector_ostream OS(Buf);
  if (expandMacro(OS, M.Body, M.Parameters, Arguments, M.Locals, EndLoc))
    return true;
  std::unique_ptr<MemoryBuffer> Expansion =
      MemoryBuffer::getMemBufferCopy(OS.str(), "<expansion>");

  // Jump to the expanded statement and prime the lexer.
  CurBuffer = SrcMgr.AddNewSourceBuffer(std::move(Expansion), EndLoc);
  if (writesPreprocessed()) {
    const char *Begin = Loc.getPointer() + 1; // After the '%'.
    while (*Begin == ' ' || *Begin == '\t')
      ++Begin;
    Replacements[Begin] = {EndLoc.getPointer(), CurBuffer};
  }
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer());
  EndStatementAtEOFStack.push_back(false);
  Lex();
  return false;
}

void MasmParser::instantiateMacroLikeBody(MCAsmMacro *M, SMLoc DirectiveLoc,
                                          raw_svector_ostream &OS) {
  instantiateMacroLikeBody(M, DirectiveLoc, /*ExitLoc=*/getTok().getLoc(), OS);
}
void MasmParser::instantiateMacroLikeBody(MCAsmMacro *M, SMLoc DirectiveLoc,
                                          SMLoc ExitLoc,
                                          raw_svector_ostream &OS) {
  OS << "endm\n";

  std::unique_ptr<MemoryBuffer> Instantiation =
      MemoryBuffer::getMemBufferCopy(OS.str(), "<instantiation>");

  // Create the macro instantiation object and add to the current macro
  // instantiation stack.
  MacroInstantiation *MI =
      new MacroInstantiation{DirectiveLoc, CurBuffer, ExitLoc,
                             TheCondStack.size(), getTok().getLoc()};
  ActiveMacros.push_back(MI);

  // Jump to the macro instantiation and prime the lexer.
  CurBuffer = SrcMgr.AddNewSourceBuffer(std::move(Instantiation), SMLoc());
  Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer());
  EndStatementAtEOFStack.push_back(true);
  Lex();
}

/// parseDirectiveRepeat
///   ::= ("repeat" | "rept") count
///       body
///     endm
bool MasmParser::parseDirectiveRepeat(SMLoc DirectiveLoc, StringRef Dir) {
  const MCExpr *CountExpr;
  SMLoc CountLoc = getTok().getLoc();
  if (parseExpression(CountExpr))
    return true;

  int64_t Count;
  if (!CountExpr->evaluateAsAbsolute(Count, getStreamer().getAssemblerPtr())) {
    return Error(CountLoc, "unexpected token in '" + Dir + "' directive");
  }

  if (check(Count < 0, CountLoc, "Count is negative") || parseEOL())
    return true;

  // Lex the repeat definition.
  MCAsmMacro *M = parseMacroLikeBody(DirectiveLoc);
  if (!M)
    return true;

  // Macro instantiation is lexical, unfortunately. We construct a new buffer
  // to hold the macro body with substitutions.
  SmallString<256> Buf;
  raw_svector_ostream OS(Buf);
  while (Count--) {
    if (expandMacro(OS, M->Body, {}, {}, M->Locals, getTok().getLoc()))
      return true;
  }
  instantiateMacroLikeBody(M, DirectiveLoc, OS);

  return false;
}

/// parseDirectiveWhile
/// ::= "while" expression
///       body
///     endm
bool MasmParser::parseDirectiveWhile(SMLoc DirectiveLoc) {
  const MCExpr *CondExpr;
  SMLoc CondLoc = getTok().getLoc();
  if (parseExpression(CondExpr))
    return true;

  // Lex the repeat definition.
  MCAsmMacro *M = parseMacroLikeBody(DirectiveLoc);
  if (!M)
    return true;

  // Macro instantiation is lexical, unfortunately. We construct a new buffer
  // to hold the macro body with substitutions.
  SmallString<256> Buf;
  raw_svector_ostream OS(Buf);
  int64_t Condition;
  if (!CondExpr->evaluateAsAbsolute(Condition, getStreamer().getAssemblerPtr()))
    return Error(CondLoc, "expected absolute expression in 'while' directive");
  if (Condition) {
    // Instantiate the macro, then resume at this directive to recheck the
    // condition.
    if (expandMacro(OS, M->Body, {}, {}, M->Locals, getTok().getLoc()))
      return true;
    instantiateMacroLikeBody(M, DirectiveLoc, /*ExitLoc=*/DirectiveLoc, OS);
  }

  return false;
}

/// parseDirectiveFor
/// ::= ("for" | "irp") symbol [":" qualifier], <values>
///       body
///     endm
bool MasmParser::parseDirectiveFor(SMLoc DirectiveLoc, StringRef Dir) {
  MCAsmMacroParameter Parameter;
  MCAsmMacroArguments A;
  if (check(parseIdentifier(Parameter.Name),
            "expected identifier in '" + Dir + "' directive"))
    return true;

  // Parse optional qualifier (default value, or "req")
  if (parseOptionalToken(AsmToken::Colon)) {
    if (parseOptionalToken(AsmToken::Equal)) {
      // Default value
      SMLoc ParamLoc;

      ParamLoc = Lexer.getLoc();
      std::string Value;
      if (parseMacroArgument(Value))
        return true;
      if (!Value.empty())
        Parameter.Value.emplace_back(AsmToken::String,
                                     getContext().allocateString(Value));
    } else {
      SMLoc QualLoc;
      StringRef Qualifier;

      QualLoc = Lexer.getLoc();
      if (parseIdentifier(Qualifier))
        return Error(QualLoc, "missing parameter qualifier for "
                              "'" +
                                  Parameter.Name + "' in '" + Dir +
                                  "' directive");

      if (Qualifier.equals_insensitive("req"))
        Parameter.Required = true;
      else
        return Error(QualLoc,
                     Qualifier + " is not a valid parameter qualifier for '" +
                         Parameter.Name + "' in '" + Dir + "' directive");
    }
  }

  if (getTok().isNot(AsmToken::Comma))
    return TokError("expected comma in '" + Dir + "' directive");
  Lex(DoNotExpandMacros);
  std::string List;
  SMLoc ListLoc = getTok().getLoc(), EndLoc;
  if (getTok().getString().starts_with("<") &&
      isAngleBracketString(ListLoc, EndLoc, /*AllowsContinuation=*/true)) {
    const char *Begin = ListLoc.getPointer() + 1;
    List =
        angleBracketString(StringRef(Begin, EndLoc.getPointer() - Begin - 1));
    llvm::erase_if(List, [](char C) { return C == '\n' || C == '\r'; });
    jumpToLoc(EndLoc, CurBuffer, EndStatementAtEOFStack.back());
    Lex();
  } else if (parseTextItem(List)) {
    return Error(ListLoc, "values in '" + Dir +
                              "' directive must be enclosed in angle brackets");
  }
  if (getTok().isNot(AsmToken::EndOfStatement))
    return TokError("expected newline");

  if (!List.empty()) {
    // The arguments are in the text, not in this buffer.
    const unsigned Buffer = CurBuffer;
    const SMLoc Loc = getTok().getLoc();
    CurBuffer = SrcMgr.AddNewSourceBuffer(
        MemoryBuffer::getMemBufferCopy(List + "\n", "<instantiation>"),
        ListLoc);
    Lexer.setBuffer(SrcMgr.getMemoryBuffer(CurBuffer)->getBuffer(), nullptr,
                    /*EndStatementAtEOF=*/true);
    EndStatementAtEOFStack.push_back(true);
    Lex(DoNotExpandMacros);
    bool HasError = false;
    while (!HasError) {
      std::string Value;
      MCAsmMacroArgument &Argument = A.emplace_back();
      if (parseMacroArgument(Value)) {
        HasError = true;
        break;
      }
      if (!Value.empty())
        Argument.emplace_back(AsmToken::String,
                              getContext().allocateString(Value));
      else if (Parameter.Required)
        HasError = Error(ListLoc, "missing value for required parameter '" +
                                      Parameter.Name + "'");
      else
        Argument = Parameter.Value;
      if (getTok().isNot(AsmToken::Comma))
        break;
      Lex(DoNotExpandMacros);
    }
    EndStatementAtEOFStack.pop_back();
    jumpToLoc(Loc, Buffer, EndStatementAtEOFStack.back());
    Lex();
    if (HasError)
      return addErrorSuffix(" in arguments for '" + Dir + "' directive");
  }
  if (parseEOL())
    return true;

  // Lex the for definition.
  MCAsmMacro *M = parseMacroLikeBody(DirectiveLoc);
  if (!M)
    return true;

  // Macro instantiation is lexical, unfortunately. We construct a new buffer
  // to hold the macro body with substitutions.
  SmallString<256> Buf;
  raw_svector_ostream OS(Buf);

  for (const MCAsmMacroArgument &Arg : A) {
    if (expandMacro(OS, M->Body, Parameter, Arg, M->Locals, getTok().getLoc()))
      return true;
  }

  instantiateMacroLikeBody(M, DirectiveLoc, OS);

  return false;
}

/// parseDirectiveForc
/// ::= ("forc" | "irpc") symbol, <string>
///       body
///     endm
bool MasmParser::parseDirectiveForc(SMLoc DirectiveLoc, StringRef Directive) {
  MCAsmMacroParameter Parameter;

  std::string Argument;
  if (check(parseIdentifier(Parameter.Name),
            "expected identifier in '" + Directive + "' directive") ||
      check(getTok().isNot(AsmToken::Comma),
            "expected comma in '" + Directive + "' directive"))
    return true;
  Lex(DoNotExpandMacros);
  if (parseAngleBracketString(Argument)) {
    // Match ml64.exe; treat all characters to end of statement as a string,
    // ignoring comment markers, then discard anything following a space (using
    // the C locale).
    Argument = parseStringTo(AsmToken::EndOfStatement);
    if (getTok().is(AsmToken::EndOfStatement))
      Argument += getTok().getString();
    size_t End = 0;
    for (; End < Argument.size(); ++End) {
      if (isSpace(Argument[End]))
        break;
    }
    Argument.resize(End);
  }
  if (parseEOL())
    return true;

  // Lex the irpc definition.
  MCAsmMacro *M = parseMacroLikeBody(DirectiveLoc);
  if (!M)
    return true;

  // Macro instantiation is lexical, unfortunately. We construct a new buffer
  // to hold the macro body with substitutions.
  SmallString<256> Buf;
  raw_svector_ostream OS(Buf);

  StringRef Values(Argument);
  for (std::size_t I = 0, End = Values.size(); I != End; ++I) {
    MCAsmMacroArgument Arg;
    Arg.emplace_back(AsmToken::Identifier, Values.substr(I, 1));

    if (expandMacro(OS, M->Body, Parameter, Arg, M->Locals, getTok().getLoc()))
      return true;
  }

  instantiateMacroLikeBody(M, DirectiveLoc, OS);

  return false;
}

bool MasmParser::parseDirectiveMSEmit(SMLoc IDLoc, ParseStatementInfo &Info,
                                      size_t Len) {
  const MCExpr *Value;
  SMLoc ExprLoc = getLexer().getLoc();
  if (parseExpression(Value))
    return true;
  const MCConstantExpr *MCE = dyn_cast<MCConstantExpr>(Value);
  if (!MCE)
    return Error(ExprLoc, "unexpected expression in _emit");
  uint64_t IntValue = MCE->getValue();
  if (!isUInt<8>(IntValue) && !isInt<8>(IntValue))
    return Error(ExprLoc, "literal value out of range for directive");

  Info.AsmRewrites->emplace_back(AOK_Emit, IDLoc, Len);
  return false;
}

bool MasmParser::parseDirectiveMSAlign(SMLoc IDLoc, ParseStatementInfo &Info) {
  const MCExpr *Value;
  SMLoc ExprLoc = getLexer().getLoc();
  if (parseExpression(Value))
    return true;
  const MCConstantExpr *MCE = dyn_cast<MCConstantExpr>(Value);
  if (!MCE)
    return Error(ExprLoc, "unexpected expression in align");
  uint64_t IntValue = MCE->getValue();
  if (!isPowerOf2_64(IntValue))
    return Error(ExprLoc, "literal value not a power of two greater then zero");

  Info.AsmRewrites->emplace_back(AOK_Align, IDLoc, 5, Log2_64(IntValue));
  return false;
}

bool MasmParser::parseDirectiveRadix(SMLoc DirectiveLoc) {
  const SMLoc Loc = getLexer().getLoc();
  std::string RadixStringRaw = parseStringTo(AsmToken::EndOfStatement);
  StringRef RadixString = StringRef(RadixStringRaw).trim();
  unsigned Radix;
  if (RadixString.getAsInteger(10, Radix)) {
    return Error(Loc,
                 "radix must be a decimal number in the range 2 to 16; was " +
                     RadixString);
  }
  if (Radix < 2 || Radix > 16)
    return Error(Loc, "radix must be in the range 2 to 16; was " +
                          std::to_string(Radix));
  getLexer().setMasmDefaultRadix(Radix);
  return false;
}

/// parseDirectiveEcho
///   ::= "echo" message
bool MasmParser::parseDirectiveEcho(SMLoc DirectiveLoc, const char *Text) {
  std::string Message =
      takeMessage(Text ? Text : getTok().getLoc().getPointer());
  if (IsFirstPass || PreprocessedOS)
    return false;
  llvm::outs() << Message;
  if (!StringRef(Message).ends_with("\n"))
    llvm::outs() << '\n';
  return false;
}

// We are comparing pointers, but the pointers are relative to a single string.
// Thus, this should always be deterministic.
static int rewritesSort(const AsmRewrite *AsmRewriteA,
                        const AsmRewrite *AsmRewriteB) {
  if (AsmRewriteA->Loc.getPointer() < AsmRewriteB->Loc.getPointer())
    return -1;
  if (AsmRewriteB->Loc.getPointer() < AsmRewriteA->Loc.getPointer())
    return 1;

  // It's possible to have a SizeDirective, Imm/ImmPrefix and an Input/Output
  // rewrite to the same location.  Make sure the SizeDirective rewrite is
  // performed first, then the Imm/ImmPrefix and finally the Input/Output.  This
  // ensures the sort algorithm is stable.
  if (AsmRewritePrecedence[AsmRewriteA->Kind] >
      AsmRewritePrecedence[AsmRewriteB->Kind])
    return -1;

  if (AsmRewritePrecedence[AsmRewriteA->Kind] <
      AsmRewritePrecedence[AsmRewriteB->Kind])
    return 1;
  llvm_unreachable("Unstable rewrite sort.");
}

bool MasmParser::defineMacro(StringRef Name, StringRef Value) {
  Variable &Var = Variables[Name.lower()];
  if (Var.Name.empty()) {
    Var.Name = getContext().allocateString(Name);
  } else if (Var.Redefinable == Variable::NOT_REDEFINABLE) {
    return Error(SMLoc(), "invalid variable redefinition");
  } else if (Var.Redefinable == Variable::WARN_ON_REDEFINITION &&
             Warning(SMLoc(), "redefining '" + Name +
                                  "', already defined on the command line")) {
    return true;
  }
  Var.Redefinable = Variable::WARN_ON_REDEFINITION;
  Var.IsText = true;
  Var.TextValue = Value.str();
  return false;
}

bool MasmParser::lookUpField(StringRef Name, AsmFieldInfo &Info) const {
  const std::pair<StringRef, StringRef> BaseMember = Name.split('.');
  const StringRef Base = BaseMember.first, Member = BaseMember.second;
  return lookUpField(Base, Member, Info);
}

bool MasmParser::lookUpField(StringRef Base, StringRef Member,
                             AsmFieldInfo &Info) const {
  if (Base.empty())
    return true;

  AsmFieldInfo BaseInfo;
  if (Base.contains('.') && !lookUpField(Base, BaseInfo))
    Base = BaseInfo.Type.Name;

  const StructInfo *Structure = findStruct(Base);
  if (const AsmTypeInfo *Known = findKnownType(Base))
    Structure = findStruct(Known->Name);
  if (Structure)
    return lookUpField(*Structure, Member, Info);

  return true;
}

const StructInfo *MasmParser::findStruct(StringRef Name) const {
  auto TypedefIt = Typedefs.find(Name.lower());
  if (TypedefIt != Typedefs.end() &&
      TypedefIt->second.Kind == QualifiedType::QT_STRUCT)
    Name = TypedefIt->second.Name;
  auto StructIt = Structs.find(Name.lower());
  if (StructIt != Structs.end())
    return &StructIt->second;
  return FirstPass && !IgnoreFirstPass ? FirstPass->findStruct(Name) : nullptr;
}

bool MasmParser::lookUpField(const StructInfo &Structure, StringRef Member,
                             AsmFieldInfo &Info) const {
  if (Member.empty()) {
    Info.Type.Name = Structure.Name;
    Info.Type.Size = Structure.Size;
    Info.Type.ElementSize = Structure.Size;
    Info.Type.Length = 1;
    return false;
  }

  std::pair<StringRef, StringRef> Split = Member.split('.');
  const StringRef FieldName = Split.first, FieldMember = Split.second;

  if (const StructInfo *Other = findStruct(FieldName))
    return lookUpField(*Other, FieldMember, Info);

  auto FieldIt = Structure.FieldsByName.find(FieldName.lower());
  if (FieldIt == Structure.FieldsByName.end())
    return true;

  const FieldInfo &Field = Structure.Fields[FieldIt->second];
  if (FieldMember.empty()) {
    Info.Offset += Field.Offset;
    Info.Type.Size = Field.SizeOf;
    Info.Type.ElementSize = Field.Type;
    Info.Type.Length = Field.LengthOf;
    Info.Type.FirstLength = Field.FirstLength;
    if (Field.Contents.FT == FT_STRUCT)
      Info.Type.Name = Field.Contents.StructInfo.Structure.Name;
    else
      Info.Type.Name = "";
    return false;
  }

  if (Field.Contents.FT != FT_STRUCT)
    return true;
  const StructFieldInfo &StructInfo = Field.Contents.StructInfo;

  if (lookUpField(StructInfo.Structure, FieldMember, Info))
    return true;

  Info.Offset += Field.Offset;
  return false;
}

bool MasmParser::lookUpType(StringRef Name, AsmTypeInfo &Info) const {
  unsigned Size = StringSwitch<unsigned>(Name)
                      .CasesLower({"byte", "db", "sbyte"}, 1)
                      .CasesLower({"word", "dw", "sword"}, 2)
                      .CasesLower({"dword", "dd", "sdword"}, 4)
                      .CasesLower({"fword", "df"}, 6)
                      .CasesLower({"qword", "dq", "sqword"}, 8)
                      .CaseLower("real4", 4)
                      .CaseLower("real8", 8)
                      .CasesLower({"real10", "tbyte", "dt"}, 10)
                      .CaseLower("mmword", 8)
                      .CasesLower({"oword", "xmmword"}, 16)
                      .CaseLower("ymmword", 32)
                      .CaseLower("zmmword", 64)
                      .Default(0);
  if (Size) {
    Info.Name = Name;
    Info.ElementSize = Size;
    Info.Length = 1;
    Info.Size = Size;
    return false;
  }

  QualifiedType Type;
  if (const StructInfo *Structure = findStruct(Name)) {
    Type.Name = Structure->Name;
    Type.Size = Structure->Size;
  } else if (!findDataType(Name, Type) || Type.Kind == QualifiedType::QT_CODE ||
             Type.Kind == QualifiedType::QT_PROTO) {
    return true;
  }
  Info.Name = Type.Name;
  Info.ElementSize = Type.Size;
  Info.Length = 1;
  Info.Size = Type.Size;
  return false;
}

bool MasmParser::isMasmCodeType(StringRef Name) const {
  QualifiedType Type;
  if (findDataType(Name, Type))
    return !Type.Far && (Type.Kind == QualifiedType::QT_CODE ||
                         Type.Kind == QualifiedType::QT_PROTO);
  return Name.equals_insensitive("near") || Name.equals_insensitive("near32") ||
         Name.equals_insensitive("proc");
}

/// The TYPEDEF or RECORD of that name.
bool MasmParser::findDataType(StringRef Name, QualifiedType &Type) const {
  const std::string Key = Name.lower();
  auto TypedefIt = Typedefs.find(Key);
  if (TypedefIt != Typedefs.end()) {
    Type = TypedefIt->second;
    return true;
  }
  auto RecordIt = Records.find(Key);
  if (RecordIt != Records.end()) {
    Type = QualifiedType();
    Type.Kind = QualifiedType::QT_RECORD;
    Type.Name = RecordIt->second.Name;
    Type.Size = RecordIt->second.Size;
    return true;
  }
  return false;
}

bool MasmParser::isRegisterName(StringRef Name) {
  // (Through the lexer, which the target parser reads; the token is taken
  // back unless it is a register.)
  Lexer.UnLex(AsmToken(AsmToken::Identifier, Name));
  MCRegister Reg;
  SMLoc StartLoc, EndLoc;
  if (getTargetParser().tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return true;
  Lexer.Lex();
  return false;
}

bool MasmParser::checkReservedName(StringRef Name, SMLoc Loc) {
  const std::string Key = Name.lower();
  // ML.EXE: a register, and in 32-bit code a language type, is no name.
  if (!Name.empty() && (isRegisterName(Name) ||
                        (!is64Bit() && StringSwitch<bool>(Key)
                                           .Cases({"c", "stdcall", "pascal",
                                                  "syscall", "basic"}, true)
                                           .Case("fortran", true)
                                           .Default(false))))
    return Error(Loc, "A2008:syntax error : " + Name);
  return false;
}

bool MasmParser::checkSymbolName(StringRef Name, SMLoc Loc) {
  const std::string Key = Name.lower();
  if (checkReservedName(Name, Loc))
    return true;
  // ML.EXE: a LABEL of no type took the name.
  if (FailedLabels.contains(Key))
    return Error(Loc, "A2004:symbol type conflict : " + Name);
  if (const MCSymbol *Sym = getContext().lookupSymbol(Name))
    if (PlainExterns.count(Sym))
      return Error(Loc, "A2005:symbol redefinition : " + Name);
  if (Records.count(Key) || RecordFields.count(Key) || Typedefs.count(Key) ||
      (!OpenProcs.empty() && OpenProcs.back().VariablesByName.count(Key))) {
    // ML.EXE: by the name of the variable as it was defined.
    if (!OpenProcs.empty()) {
      const MasmProcedure &Proc = OpenProcs.back();
      auto It = Proc.VariablesByName.find(Key);
      if (It != Proc.VariablesByName.end() &&
          It->second < Proc.Variables.size())
        return Error(Loc, "'" + Proc.Variables[It->second].Name +
                              "' is already defined");
    }
    return Error(Loc, "'" + Name + "' is already defined");
  }
  adoptDefinitionSpelling(Name);
  return false;
}

/// OPTION CASEMAP:NOTPUBLIC: a symbol has the name as its definition (or
/// EXTERN) writes it, whatever the references before wrote.
void MasmParser::adoptDefinitionSpelling(StringRef Name) {
  if (getContext().getMasmCaseMap() != MCContext::MasmCaseMap::NotPublic)
    return;
  MCSymbol *Sym = getContext().lookupSymbol(Name);
  if (Sym && !UpperCaseSymbols.count(Sym) && Sym->getName() != Name &&
      Sym->getName().equals_insensitive(Name))
    getContext().renameSymbol(*Sym, Name);
}

bool MasmParser::checkNotRegister() {
  MCRegister Reg;
  SMLoc StartLoc, EndLoc;
  if (getTok().isNot(AsmToken::Identifier))
    return false;
  const AsmToken Tok = getTok();
  if (getTargetParser().tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(Tok.getLoc(), "'" + Tok.getString() + "' is a register");
  return false;
}

/// Is there a definition with that name? (For IFDEF, 'struct.field' is one.)
bool MasmParser::isNameTaken(StringRef Name) const {
  const SaveAndRestore OwnOnly(IgnoreFirstPass, true);
  const std::string Key = Name.lower();
  if (Structs.count(Key) || Records.count(Key) || RecordFields.count(Key) ||
      Typedefs.count(Key))
    return true;
  if (!OpenProcs.empty() && OpenProcs.back().VariablesByName.count(Key))
    return true;
  for (StringRef Symbol : {Name, StringRef(Key)})
    if (const MCSymbol *Sym = Ctx.lookupSymbol(Symbol))
      if (!Sym->isUndefined())
        return true;
  AsmFieldInfo Info;
  return Name.contains('.') && !lookUpField(Name, Info);
}

bool MasmParser::lookUpMasmFrameVariable(StringRef Name, int64_t &Offset,
                                         AsmTypeInfo &Type) const {
  if (OpenProcs.empty())
    return true;
  const MasmProcedure &Proc = OpenProcs.back();
  auto It = Proc.VariablesByName.find(Name.lower());
  if (It == Proc.VariablesByName.end())
    return true;
  const FrameVariable &V = Proc.Variables[It->second];
  Offset = V.Offset;
  Type.Name = V.Type.Name;
  Type.ElementSize = V.Type.Size;
  Type.Length = V.Length;
  Type.Size = V.Type.Size * V.Length;
  return false;
}

/// 2^Width - 1 as ML64.EXE computes it: nothing for 64 bits.
static uint64_t getRecordMask(unsigned Width) {
  return Width < 64 ? (uint64_t(1) << Width) - 1 : 0;
}

bool MasmParser::parseMasmRecordExpr(int64_t &Value, bool &Found) {
  Found = false;
  if (Records.empty() || getTok().isNot(AsmToken::Identifier))
    return false;
  const std::string Word = getTok().getString().lower();
  const AsmToken Next = Lexer.peekTok();

  // (The end of the statement stays: EQU goes there too.)
  auto SkipToEndOfLine = [&](SMLoc Loc, const Twine &Msg) {
    const std::string Text = Msg.str();
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
    return Error(Loc, Text);
  };

  const bool IsMask = Word == "mask";
  if (IsMask || Word == "width") {
    if (Next.isNot(AsmToken::Identifier)) {
      // ML.EXE: only a name, not in parentheses. (An unknown one is that.)
      AsmToken Tokens[2];
      if (Next.is(AsmToken::LParen) && Lexer.peekTokens(Tokens) == 2 &&
          Tokens[1].is(AsmToken::Identifier)) {
        const StringRef Inner = Tokens[1].getString();
        if (!RecordFields.count(Inner.lower()) &&
            !Records.count(Inner.lower()) && !getContext().lookupSymbol(Inner))
          return SkipToEndOfLine(Tokens[1].getLoc(),
                                 "A2006:undefined symbol : " + Inner);
      }
      if (Next.is(AsmToken::EndOfStatement) || Next.is(AsmToken::Comma) ||
          Next.is(AsmToken::LBrac))
        return SkipToEndOfLine(
            getTok().getLoc(), "A2081:missing operand after unary operator");
      if (Next.is(AsmToken::LParen) || Next.is(AsmToken::Integer) ||
          Next.is(AsmToken::Minus))
        return SkipToEndOfLine(getTok().getLoc(),
                               "A2009:syntax error in expression");
      return false;
    }
    const std::string Name = Next.getString().lower();
    auto FieldIt = RecordFields.find(Name);
    auto RecordIt = Records.find(Name);
    if (FieldIt != RecordFields.end()) {
      const RecordField &Field = FieldIt->second;
      Value = IsMask ? getRecordMask(Field.Width) << Field.Shift : Field.Width;
    } else if (RecordIt != Records.end()) {
      const unsigned Width = RecordIt->second.Width;
      Value = IsMask ? getRecordMask(Width) : Width;
    } else if (!getContext().lookupSymbol(Next.getString())) {
      // ML.EXE: of a name that is not known. (Both eaten.)
      const AsmToken Unknown = Next;
      Lex();
      Lex();
      eatToEndOfStatement();
      return Error(Unknown.getLoc(),
                   "A2006:undefined symbol : " + Unknown.getString());
    } else {
      return false;
    }
    Found = true;
    Lex();
    Lex();
    return false;
  }

  // ML.EXE: a record or its field, then a number: no operator between.
  if (Next.is(AsmToken::Integer) &&
      (RecordFields.count(Word) || Records.count(Word))) {
    Lex();
    const SMLoc Loc = getTok().getLoc();
    // (Up to the end of the statement, which stays: EQU goes there too.)
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
    return Error(Loc, "A2206:missing operator in expression");
  }
  auto FieldIt = RecordFields.find(Word);
  if (FieldIt != RecordFields.end()) {
    Found = true;
    Value = FieldIt->second.Shift;
    Lex();
    return false;
  }

  auto RecordIt = Records.find(Word);
  if (RecordIt == Records.end() ||
      !(Next.is(AsmToken::Less) || Next.is(AsmToken::LessGreater) ||
        Next.is(AsmToken::LCurly)))
    return false;
  Found = true;
  Lex();
  uint64_t Bits;
  if (parseRecordInitializer(RecordIt->second, Bits, /*Base=*/std::nullopt,
                             /*InExpression=*/true))
    return true;
  Value = Bits;
  return false;
}

/// TYPE, SIZEOF, LENGTHOF, SIZE or LENGTH of a type, a variable or a field.
bool MasmParser::parseMasmSizeOperator(int64_t &Value, bool &Found) {
  Found = false;
  enum {
    Element,
    All,
    Count,
    None
  } Op = StringSwitch<decltype(Op)>(getTok().getString())
             .CaseLower("type", Element)
             .CasesLower({"size", "sizeof"}, All)
             .CasesLower({"length", "lengthof"}, Count)
             .Default(None);
  if (Op == None)
    return false;
  const bool IsFirstOnly = !getTok().getString().ends_with_insensitive("of");

  AsmToken Next[2];
  const size_t Read = Lexer.peekTokens(Next);
  const bool InParens = Read == 2 && Next[0].is(AsmToken::LParen);
  if (!Read || Next[InParens].isNot(AsmToken::Identifier))
    return false;
  const StringRef Name = Next[InParens].getIdentifier();
  if (isMasmShortDataDirective(Name))
    return Error(Next[InParens].getLoc(), "A2008:syntax error : " + Name);
  // ML.EXE: SIZEOF of a constant of EXTERN is its value.
  if (Op != Element && !InParens && isMasmExternalConstant(Name)) {
    Lex();
    return false;
  }
  AsmTypeInfo Type;
  int64_t Offset;
  const AsmTypeInfo *Known = findKnownType(Name);
  AsmFieldInfo Field;
  if (!lookUpMasmFrameVariable(Name, Offset, Type) || !lookUpType(Name, Type)) {
  } else if (Known) {
    Type = *Known;
  } else if (Name.contains('.') && !lookUpField(Name, Field)) {
    Type = Field.Type;
  }
  // SIZE and LENGTH are about the first initializer.
  if (IsFirstOnly && Type.Length) {
    Type.Length = Type.FirstLength;
    Type.Size = Type.ElementSize * Type.FirstLength;
  }
  Value = Op == Element ? Type.ElementSize
          : Op == All   ? Type.Size
                        : Type.Length;
  if (!Value && Op != Count) {
    // ML64.EXE: the type of a near label is 0FF08h, that of a constant 0.
    const MCSymbol *Sym = Ctx.lookupSymbol(Name);
    bool IsLabel = Sym && !Sym->isVariable() &&
                   (Sym->isDefined() || ExternSymbols.count(Sym));
    if (FirstPass && !IsLabel && !(Sym && Sym->isVariable())) {
      // One that is defined later.
      const MCSymbol *Later = FirstPass->Ctx.lookupSymbol(Name);
      IsLabel = Later && !Later->isVariable() && Later->isDefined();
    }
    if (isMasmCodeType(Name) ||
        (Op == Element && !Known && IsLabel && !isMasmExternalConstant(Name)))
      Value = is64Bit() ? 0xFF08 : 0xFF04;
    else if (!isMasmExternalConstant(Name))
      return false;
  } else if (!Value) {
    return false;
  }

  Found = true;
  for (unsigned I = 0, E = InParens ? 3 : 2; I != E; ++I)
    Lex();
  return InParens && parseRParen();
}

/// parseRecordInitializer
///  ::= ( "<" | "{" ) [value] ( , [value] )* ( ">" | "}" )
bool MasmParser::parseRecordInitializer(const RecordInfo &Record,
                                        uint64_t &Value,
                                        std::optional<uint64_t> Base,
                                        bool InExpression) {
  const SMLoc Loc = getTok().getLoc();
  AsmToken::TokenKind EndToken;
  if (parseOptionalToken(AsmToken::LCurly))
    EndToken = AsmToken::RCurly;
  else if (parseOptionalAngleBracketOpen())
    EndToken = AsmToken::Greater;
  else
    return badRecordInitializer(Record, Loc, /*InDup=*/false);
  auto AtEnd = [&] {
    return getTok().is(EndToken) || (EndToken == AsmToken::Greater &&
                                     getTok().is(AsmToken::GreaterGreater));
  };

  Value = 0;
  bool More = true;
  bool Failed = false;
  uint64_t AllBits = 0;
  for (const RecordField &Field : Record.Fields) {
    uint64_t FieldValue = Field.Default;
    if (Base)
      FieldValue = (*Base >> (Field.Shift & 31)) &
                   maskTrailingOnes<uint64_t>(std::min(Field.Width, 32U));
    const SMLoc ValueLoc = getTok().getLoc();
    if (More && !AtEnd() && getTok().isNot(AsmToken::Comma)) {
      // ML.EXE: no '?' in a record.
      if (getTok().is(AsmToken::Question) ||
          (getTok().is(AsmToken::Identifier) && getTok().getString() == "?"))
        return TokError("A2009:syntax error in expression");
      int64_t Expr;
      if (parseAbsoluteExpression(Expr))
        return true;
      FieldValue = Expr;
    }
    // ML64.EXE: a field of 32 bits or more takes a value of as many bits as
    // the width has above a multiple of 32 (none for 32 and 64 bits).
    // (ML.EXE names each field that is wrong.)
    const unsigned Bits = Field.Width < 32 ? Field.Width : Field.Width % 32;
    if (!InExpression &&
        (Bits ? !isUIntN(Bits, FieldValue) : FieldValue != 0))
      Failed |= printError(
          ValueLoc,
          "A2071:initializer magnitude too large for specified size : " +
              Field.Name);
    // ML64.EXE: a longer record has 32 bits of data nevertheless.
    Value |= uint32_t(FieldValue << (Field.Shift & 31));
    AllBits |= FieldValue << (Field.Shift & 63);
    if (More && &Field != &Record.Fields.back()) {
      More = parseOptionalToken(AsmToken::Comma);
      // ML.EXE: the value ends on its line.
      if (More && getTok().is(AsmToken::EndOfStatement)) {
        // (The next lines are statements of their own.)
        printError(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
        // ML.EXE: the next line is a statement that starts with a number; the
        // lines up to the closing bracket are taken with it.
        const char *P = getTok().getLoc().getPointer();
        const char *Start =
            SrcMgr.getMemoryBuffer(CurBuffer)->getBufferStart();
        const char *End =
            SrcMgr.getMemoryBuffer(CurBuffer)->getBufferEnd();
        // (From the comma that ends the line.)
        while (P != Start && *P != ',')
          --P;
        while (P != End && *P != '\n')
          ++P;
        if (P == End)
          return true;
        ++P;
        const char *Q = P;
        // (Past empty lines and comments.)
        for (;;) {
          while (Q != End && (*Q == ' ' || *Q == '\t' || *Q == '\r'))
            ++Q;
          if (Q != End && *Q == ';')
            while (Q != End && *Q != '\n')
              ++Q;
          if (Q == End || *Q != '\n')
            break;
          ++Q;
        }
        if (Q != End && isDigit(*Q))
          printError(SMLoc::getFromPointer(Q), "A2008:syntax error : integer");
        const char *Close = P;
        while (Close != End && *Close != '>')
          ++Close;
        if (Close == End)
          return true;
        while (Close != End && *Close != '\n' && *Close != '\r')
          ++Close;
        jumpToLoc(SMLoc::getFromPointer(Close), CurBuffer,
                  EndStatementAtEOFStack.back());
        Lex();
        return true;
      }
    }
  }
  if (!AtEnd())
    return TokError("too many values for record '" + Record.Name + "'");
  if (EndToken == AsmToken::Greater ? parseAngleBracketClose()
                                    : parseToken(EndToken))
    return true;
  // ML.EXE: then data of 1 or 2 bytes is wrong as a whole too, if the values
  // together do not fit. (It goes on, with the variable defined.)
  if (Failed && StructInProgress.empty() && Record.Size <= 2 &&
      !isUIntN(8 * Record.Size, AllBits) &&
      !isIntN(8 * Record.Size, int64_t(AllBits)))
    printError(Loc, "A2071:initializer magnitude too large for specified size");
  return false;
}

/// ML.EXE: a scalar field in brackets is a wrong initializer, and then one
/// too many.
bool MasmParser::scalarFieldWithArrayValue(SMLoc Loc) {
  printError(Loc, "A2138:invalid data initializer");
  return printError(Loc, "A2036:too many initial values for structure");
}

/// ML.EXE: A2179, then a message about what follows: in DUP the missing ')',
/// else a syntax error "in structure".
bool MasmParser::badRecordInitializer(const RecordInfo &Record, SMLoc Loc,
                                      bool InDup) {
  printError(Loc, "expected an initializer for record '" + Record.Name + "'");
  return printError(Loc, InDup ? "A2065:expected : )"
                               : "A2008:syntax error : in structure");
}

bool MasmParser::parseRecordInstList(const RecordInfo &Record,
                                     SmallVectorImpl<const MCExpr *> &Values,
                                     const AsmToken::TokenKind EndToken,
                                     unsigned *FirstLength) {
  do {
    if (getTok().is(AsmToken::Less) || getTok().is(AsmToken::LessLess) ||
        getTok().is(AsmToken::LessGreater) || getTok().is(AsmToken::LCurly)) {
      uint64_t Value;
      if (parseRecordInitializer(Record, Value))
        return true;
      Values.push_back(MCConstantExpr::create(Value, getContext()));
    } else {
      const SMLoc Loc = getTok().getLoc();
      int64_t Repetitions;
      if (getTok().is(EndToken) || getTok().is(AsmToken::EndOfStatement) ||
          getTok().getString() == "?")
        return badRecordInitializer(Record, Loc,
                                    EndToken == AsmToken::RParen);
      if (parseAbsoluteExpression(Repetitions))
        return true;
      if (getTok().isNot(AsmToken::Identifier) ||
          !getTok().getString().equals_insensitive("dup"))
        return badRecordInitializer(Record, Loc,
                                    EndToken == AsmToken::RParen);
      if (Repetitions < 0)
        return Error(Loc, "cannot repeat value a negative number of times");
      if (FirstLength)
        *FirstLength = Repetitions;
      Lex(); // Eat 'dup'.
      SmallVector<const MCExpr *, 1> DuplicatedValues;
      if (parseToken(AsmToken::LParen,
                     "parentheses required for 'dup' contents") ||
          parseRecordInstList(Record, DuplicatedValues, AsmToken::RParen) ||
          parseRParen())
        return true;
      for (int64_t I = 0; I < Repetitions; ++I)
        Values.append(DuplicatedValues.begin(), DuplicatedValues.end());
    }
    FirstLength = nullptr;
    // Continue if we see a comma. (Also, allow line continuation.)
    if (!parseOptionalToken(AsmToken::Comma))
      return false;
    // ML.EXE: a value in brackets or braces ends on its line.
    if ((EndToken == AsmToken::Greater || EndToken == AsmToken::RCurly) &&
        getTok().is(AsmToken::EndOfStatement))
      return Error(getTok().getLoc(),
                   "A2045:missing angle bracket or brace in literal");
    parseOptionalToken(AsmToken::EndOfStatement);
  } while (true);
}

/// parseQualifiedType
///  ::= [ "near" | "far" ] "ptr" [type]
///    | "near" | "far" | "proc"
///    | simple type | STRUCT, UNION, RECORD or TYPEDEF name
bool MasmParser::parseQualifiedType(QualifiedType &Type) {
  Type = QualifiedType();
  const AsmToken Tok = getTok();
  if (Tok.isNot(AsmToken::Identifier))
    return TokError("expected a type");
  const StringRef Word = Tok.getIdentifier();
  auto AtPtr = [&] {
    return getTok().is(AsmToken::Identifier) &&
           getTok().getString().equals_insensitive("ptr");
  };

  const bool Far =
      Word.equals_insensitive("far") || Word.equals_insensitive("far32");
  const bool Near =
      Word.equals_insensitive("near") || Word.equals_insensitive("near32");
  if (Near || Far)
    Lex();
  if (AtPtr()) {
    Lex();
    unsigned Referent = unsigned(codeview::SimpleTypeKind::Void);
    if (getTok().is(AsmToken::Identifier)) {
      const StringRef Name = getTok().getIdentifier();
      AsmTypeInfo Known;
      // The name can be that of a structure which is defined later.
      if (!AtPtr() && lookUpType(Name, Known) && !isNameTaken(Name) &&
          !DirectiveKindMap.count(Name.lower()) &&
          !ExtensionDirectiveMap.count(Name.lower()) &&
          !Name.equals_insensitive("near") && !Name.equals_insensitive("far") &&
          !Name.equals_insensitive("near32") &&
          !Name.equals_insensitive("far32")) {
        Referent = getNamedDebugType(Name);
        Lex();
      } else {
        QualifiedType To;
        if (parseQualifiedType(To))
          return true;
        Referent = To.DebugType;
        if (!Near && !is64Bit() &&
            (To.Kind == QualifiedType::QT_CODE ||
             To.Kind == QualifiedType::QT_PROTO))
          Type.Far = To.Far;
        // It is void itself, but for ML64.EXE not as a referent.
        if (is64Bit() && To.Name.equals_insensitive("ymmword"))
          Type.DebugType = codeview::TypeIndex::VoidPointer64().getIndex();
      }
    }
    Type.Kind = QualifiedType::QT_POINTER;
    Type.Far |= Far;
    Type.Size = Type.Far ? 6 : is64Bit() ? 8 : 4;
    if (!Type.DebugType)
      Type.DebugType = getPointerDebugType(Referent, Type.Far);
    return false;
  }

  if (Near || Far || Word.equals_insensitive("proc")) {
    if (!Near && !Far)
      Lex();
    Type.Kind = QualifiedType::QT_CODE;
    Type.Far = Far;
    Type.DebugType = getLabelDebugType(Far);
    return false;
  }

  if (Word.equals_insensitive("proto")) {
    Lex();
    return parsePrototype(Type);
  }

  AsmTypeInfo Info;
  const bool IsDataDirective = StringSwitch<bool>(Word)
                                   .CasesLower({"db", "dw", "dd"}, true)
                                   .CasesLower({"df", "dq"}, true)
                                   .Default(false);
  if (findDataType(Word, Type)) {
    if (Type.Kind == QualifiedType::QT_RECORD)
      Type.DebugType = getNamedDebugType(Type.Name);
  } else if (IsDataDirective && is64Bit()) {
    // ML64.EXE: a type of its own, and not of the size of that directive.
    const StringRef Like = StringSwitch<StringRef>(Word.lower())
                               .Case("db", "byte")
                               .Case("dw", "word")
                               .Case("dd", "dword")
                               .Case("df", "fword")
                               .Default("qword");
    Type.Kind = QualifiedType::QT_INTEGRAL;
    Type.Name = Word;
    Type.Size = StringSwitch<unsigned>(Like)
                    .Case("byte", 4)
                    .Case("word", 8)
                    .Case("dword", 16)
                    .Case("fword", 4)
                    .Default(8);
    Type.DebugType = getDebugDataType(Like);
  } else if (IsDataDirective || lookUpType(Word, Info)) {
    return TokError("unrecognized type");
  } else {
    Type.Size = Info.Size;
    if (const StructInfo *Structure = findStruct(Word)) {
      Type.Kind = QualifiedType::QT_STRUCT;
      Type.Name = Structure->Name;
      Type.DebugType = getNamedDebugType(Type.Name);
    } else {
      Type.Kind = Word.starts_with_insensitive("real")
                      ? QualifiedType::QT_REAL
                      : QualifiedType::QT_INTEGRAL;
      Type.Name = Word;
      Type.DebugType = getDebugDataType(Word);
    }
  }
  Lex();
  return false;
}

/// parseDirectiveLabel
///  ::= name "label" type
bool MasmParser::parseDirectiveLabel(StringRef Name, SMLoc NameLoc) {
  if (!StructInProgress.empty())
    return Error(NameLoc, "LABEL is not allowed in a structure");
  QualifiedType Type;
  if (checkForValidSection() || checkSymbolName(Name, NameLoc))
    return addErrorSuffix(" in LABEL directive");
  // ML.EXE: the name is taken all the same.
  const SMLoc TypeLoc = getTok().getLoc();
  if (parseQualifiedType(Type)) {
    FailedLabels.insert(Name.lower());
    addErrorSuffix(" in LABEL directive");
    return Error(TypeLoc, "A2175:invalid qualified type");
  }
  if (parseEOL())
    return addErrorSuffix(" in LABEL directive");
  if (Type.Kind == QualifiedType::QT_PROTO)
    return Error(NameLoc, "a label cannot have this type");

  MCSymbol *Sym = getContext().parseSymbol(Name);
  const bool DebugSymbol = DebugInfo && DebugInfo->Symbols;
  // ML.EXE, FLAT: CS is not the segment of data.
  if (Type.Kind == QualifiedType::QT_CODE && ModelFlat && !is64Bit())
    if (const MCSection *Sec = getStreamer().getCurrentSectionOnly())
      if (Ctx.getObjectFileType() == MCContext::IsCOFF &&
          !(static_cast<const MCSectionCOFF *>(Sec)->getCharacteristics() &
            COFF::IMAGE_SCN_CNT_CODE))
        printError(NameLoc, "A2108:use of register assumed to ERROR");
  if (Type.Kind == QualifiedType::QT_CODE) {
    // Like 'name::', see parseStatement.
    if ((getContext().getTargetOptions().X86MasmEncoding || DebugSymbol) &&
        Ctx.getObjectFileType() == MCContext::IsCOFF)
      static_cast<MCSymbolCOFF *>(Sym)->setClass(COFF::IMAGE_SYM_CLASS_LABEL);
    LabelsBeforeProc.push_back(Sym);
    if (DebugSymbol)
      DebugLabels.push_back({Sym, Name, /*Proc=*/-1, Type.Far});
  } else {
    AsmTypeInfo Info;
    Info.Name = Type.Name;
    Info.Size = Info.ElementSize = Type.Size;
    Info.Length = 1;
    KnownType[Name.lower()] = Info;
    DebugDatas.push_back({Sym, Name, Type.DebugType});
  }
  // ML64.EXE: unlike 'name:' it does not end the prologue of a procedure.
  Out.emitLabel(Sym, NameLoc);
  return false;
}

/// The index of an equal prototype.
unsigned MasmParser::getPrototype(const MasmPrototype &Prototype) {
  auto It = llvm::find(Prototypes, Prototype);
  if (It == Prototypes.end())
    It = Prototypes.insert(It, Prototype);
  return It - Prototypes.begin();
}

/// parsePrototype (PROTO has been parsed)
///  ::= prototype-typedef
///    | [ "near" | "far" ] [ language ] [ param { "," param } ]
///  param ::= [ name ] ":" ( type | "vararg" )
bool MasmParser::parsePrototype(QualifiedType &Type) {
  auto ParseWord = [&](StringRef Word) {
    if (getTok().isNot(AsmToken::Identifier) ||
        !getTok().getString().equals_insensitive(Word))
      return false;
    Lex();
    return true;
  };
  if (getTok().is(AsmToken::Identifier) &&
      findDataType(getTok().getString(), Type) &&
      Type.Kind == QualifiedType::QT_PROTO) {
    Lex();
    return false;
  }

  MasmPrototype Prototype;
  if (!is64Bit()) {
    Prototype.Far = ParseWord("far") || ParseWord("far32");
    if (!Prototype.Far && !ParseWord("near"))
      ParseWord("near32");
    Prototype.Language = parseOptionalLanguage().value_or(Language);
    // ML.EXE: no visibility in a prototype.
    if (getTok().is(AsmToken::Identifier) &&
        StringSwitch<bool>(getTok().getString().lower())
            .Cases({"public", "private", "export"}, true)
            .Default(false))
      return TokError("A2008:syntax error : " + getTok().getString());
  } else if (getTok().is(AsmToken::Identifier) &&
             StringSwitch<bool>(getTok().getString().lower())
                 .Cases({"near", "far", "near32", "far32"}, true)
                 .Default(false)) {
    // ML64.EXE: no distance.
    return TokError("A2008:syntax error : " + getTok().getString());
  } else if (peekTok().isNot(AsmToken::Colon)) {
    ParseWord("c"); // ML64.EXE ignores it.
  }
  if (getTok().is(AsmToken::Colon) || getTok().is(AsmToken::Identifier)) {
    if (!is64Bit() && Prototype.Language == ML_NONE)
      return TokError("a procedure with parameters needs a language type");
    do {
      if (!Prototype.Params.empty())
        parseOptionalToken(AsmToken::EndOfStatement); // After a comma.
      FrameVariable &V = Prototype.Params.emplace_back();
      const SMLoc Loc = getTok().getLoc();
      if (Prototype.Params.size() > 1 &&
          Prototype.Params[Prototype.Params.size() - 2].IsVarArg)
        return Error(Loc, "VARARG must be the last parameter");
      // ML.EXE: a name without ':' is a syntax error at that name.
      if (getTok().is(AsmToken::Identifier) && peekTok().isNot(AsmToken::Colon))
        return TokError("A2008:syntax error : " + getTok().getString());
      parseOptionalToken(AsmToken::Identifier);
      if (parseToken(AsmToken::Colon,
                     "expected ':' and the type of a parameter"))
        return true;
      const SMLoc TypeLoc = getTok().getLoc();
      if (ParseWord("vararg")) {
        if (!is64Bit() && Prototype.Language != ML_C &&
            Prototype.Language != ML_SYSCALL)
          return Error(TypeLoc, "VARARG needs the language type C");
        V.IsVarArg = true;
      } else if (const bool UnknownName = [&] {
                   AsmTypeInfo Info;
                   return getTok().is(AsmToken::Identifier) &&
                          lookUpType(getTok().getString(), Info) &&
                          !isMasmCodeType(getTok().getString()) &&
                          !getTok().getString().equals_insensitive("ptr") &&
                          !getTok().getString().equals_insensitive("proto") &&
                          (peekTok().is(AsmToken::EndOfStatement) ||
                           peekTok().is(AsmToken::Comma));
                 }();
                 parseQualifiedType(V.Type)) {
        // ML.EXE: an unknown type is also none.
        if (UnknownName)
          return Error(TypeLoc,
                       "A2195:parameter or local cannot have void type");
        return true;
      } else if (V.Type.Kind == QualifiedType::QT_CODE ||
                 V.Type.Kind == QualifiedType::QT_PROTO) {
        return Error(TypeLoc, "a parameter cannot have this type");
      }
    } while (parseOptionalToken(AsmToken::Comma));
  }

  Type = QualifiedType();
  Type.Kind = QualifiedType::QT_PROTO;
  Type.Far = Prototype.Far;
  Type.Prototype = getPrototype(Prototype);
  DebugType Debug;
  Debug.Kind = DebugType::Procedure;
  Debug.Referent = Type.Prototype;
  Type.DebugType = getDebugTypeNumber(Debug);
  return false;
}

/// Give a function its prototype; all must be equal.
bool MasmParser::setPrototype(MCSymbol *Sym, MasmPrototype Prototype,
                              StringRef Name, SMLoc Loc) {
  const unsigned Index = getPrototype(Prototype);
  auto [It, Inserted] = SymbolPrototypes.try_emplace(Sym, Index);
  if (!Inserted && It->second != Index) {
    // ML.EXE: by the first parameter that differs, if it has a name.
    const MasmPrototype &Old = Prototypes[It->second];
    for (size_t I = 0, E = std::min(Old.Params.size(), Prototype.Params.size());
         I != E; ++I) {
      const FrameVariable &A = Old.Params[I], &B = Prototype.Params[I];
      if (A.IsVarArg != B.IsVarArg || !(A.Type == B.Type)) {
        if (!B.Name.empty())
          return Error(Loc, "A2111:conflicting parameter definition : " +
                                B.Name);
        break;
      }
    }
    return Error(Loc,
                 "conflicting parameters or language type of '" + Name + "'");
  }
  return false;
}

/// parseDirectiveProto
///  ::= name "proto" prototype
/// The symbol is in the object file only if something refers to it.
bool MasmParser::parseDirectiveProto(StringRef Name, SMLoc NameLoc) {
  QualifiedType Type;
  if (checkSymbolName(Name, NameLoc) || parsePrototype(Type) || parseEOL())
    return addErrorSuffix(" in PROTO directive");
  auto *Sym = static_cast<MCSymbolCOFF *>(getContext().parseSymbol(Name));
  const MasmPrototype &Prototype = Prototypes[Type.Prototype];
  if (setPrototype(Sym, Prototype, Name, NameLoc))
    return true;
  DebugExternTypes.push_back(Type.DebugType);
  if (Sym->isDefined())
    return false;
  Sym->setType(COFF::IMAGE_SYM_DTYPE_FUNCTION << COFF::SCT_COMPLEX_TYPE_SHIFT);
  ExternSymbols.insert(Sym);
  decorateName(Sym, Name, Prototype.Language, Prototype.getParamBytes(4));
  return false;
}

/// parseDirectiveTypedef
///  ::= name "typedef" type
bool MasmParser::parseDirectiveTypedef(StringRef Name, SMLoc NameLoc) {
  if (checkReservedName(Name, NameLoc))
    return true;
  QualifiedType Type;
  if (parseQualifiedType(Type) || parseEOL())
    return addErrorSuffix(" in TYPEDEF directive");
  const SaveAndRestore OwnOnly(IgnoreFirstPass, true);
  auto It = Typedefs.find(Name.lower());
  if (It != Typedefs.end()) {
    if (It->second == Type)
      return false;
    // (ML.EXE takes the new type all the same.)
    It->second = Type;
    return Error(NameLoc, "redefinition of type '" + Name + "'");
  }
  AsmTypeInfo Simple;
  // (Also not a name that 'ptr name' took for that of a later structure.)
  if (isNameTaken(Name) || !lookUpType(Name, Simple) ||
      any_of(DebugTypes, [&](const DebugType &T) {
        return T.Kind == DebugType::Named && T.Name == Name.lower();
      }))
    return Error(NameLoc, "'" + Name + "' is already defined");
  Typedefs[Name.lower()] = Type;
  DebugUDTs.push_back({Name, Type.DebugType, /*IsTypedef=*/true});
  return false;
}

/// parseDirectiveRecord
///  ::= name "record" field ":" width [ "=" default ] ( , ... )*
bool MasmParser::parseDirectiveRecord(StringRef Name, SMLoc NameLoc) {
  if (checkReservedName(Name, NameLoc))
    return true;
  RecordInfo Record;
  Record.Name = Name;
  auto ParseField = [&]() -> bool {
    parseOptionalToken(AsmToken::EndOfStatement); // After a comma.
    RecordField Field;
    const SMLoc FieldLoc = getTok().getLoc();
    if (checkNotRegister())
      return true;
    if (parseIdentifier(Field.Name))
      return Error(FieldLoc, "expected the name of a field");
    if (parseToken(AsmToken::Colon, "expected ':' and the width of the field"))
      return true;
    const SMLoc WidthLoc = getTok().getLoc();
    int64_t Width, Default = 0;
    if (parseAbsoluteExpression(Width))
      return true;
    const unsigned MaxWidth = is64Bit() ? 64 : 32;
    if (Width <= 0)
      return Error(WidthLoc, "A2172:too few bits in RECORD : " + Field.Name);
    if (Width > MaxWidth)
      return Error(WidthLoc, "A2089:too many bits in RECORD : " + Field.Name);
    if (Width > MaxWidth - Record.Width)
      return Error(WidthLoc, "A2089:too many bits in RECORD : " + Name);
    const SMLoc DefaultLoc = getTok().getLoc();
    if (parseOptionalToken(AsmToken::Equal) && parseAbsoluteExpression(Default))
      return true;
    // ML64.EXE: a field of 32 or 64 bits has no room for a default (which
    // the record keeps nevertheless; it is wrong again where it is used).
    if ((Width == 32 || Width == 64) && Default)
      printError(DefaultLoc, "A2089:too many bits in RECORD : " + Field.Name);
    for (const RecordField &Other : Record.Fields)
      if (Other.Name.equals_insensitive(Field.Name))
        return Error(FieldLoc, "'" + Field.Name + "' is already defined");
    Field.Width = Width;
    Field.Default = Default; // Checked when it is used, like in ML64.EXE.
    Record.Width += Width;
    Record.Fields.push_back(Field);
    return false;
  };
  do {
    if (ParseField())
      return addErrorSuffix(" in RECORD directive");
  } while (parseOptionalToken(AsmToken::Comma));
  if (parseEOL())
    return addErrorSuffix(" in RECORD directive");

  // The last field is in the lowest bits.
  unsigned Shift = Record.Width;
  for (RecordField &Field : Record.Fields)
    Field.Shift = Shift -= Field.Width;
  Record.Size = Record.Width <= 8 ? 1 : Record.Width <= 16 ? 2 : 4;

  auto It = Records.find(Name.lower());
  if (It != Records.end()) {
    if (llvm::equal(It->second.Fields, Record.Fields,
                    [](const RecordField &A, const RecordField &B) {
                      return A.Name.equals_insensitive(B.Name) &&
                             A.Width == B.Width && A.Default == B.Default;
                    }))
      return false;
    // ML.EXE: the first field that differs.
    StringRef Differs = Name;
    for (size_t I = 0, E = std::min(It->second.Fields.size(),
                                    Record.Fields.size());
         I != E; ++I) {
      const RecordField &A = It->second.Fields[I], &B = Record.Fields[I];
      if (!A.Name.equals_insensitive(B.Name) || A.Width != B.Width ||
          A.Default != B.Default) {
        Differs = B.Name;
        break;
      }
    }
    // (ML.EXE then names the record too.)
    if (Differs != Name)
      printError(NameLoc, "A2007:non-benign record redefinition : " + Differs);
    return printError(NameLoc, "A2007:non-benign record redefinition : " + Name);
  }
  AsmTypeInfo Simple;
  if (isNameTaken(Name) || !lookUpType(Name, Simple))
    return Error(NameLoc, "'" + Name + "' is already defined");
  for (const RecordField &Field : Record.Fields)
    if (isNameTaken(Field.Name) || Field.Name.equals_insensitive(Name))
      return Error(NameLoc, "'" + Field.Name + "' is already defined");
  for (const RecordField &Field : Record.Fields)
    RecordFields[Field.Name.lower()] = Field;
  Records[Name.lower()] = std::move(Record);
  DebugUDTs.push_back({Name, getNamedDebugType(Name), /*IsTypedef=*/false});
  return false;
}

/// Data or a field of a TYPEDEF or RECORD; \p Name can be empty.
bool MasmParser::parseTypedData(const QualifiedType &Type, StringRef TypeName,
                                StringRef Name, SMLoc NameLoc) {
  switch (Type.Kind) {
  case QualifiedType::QT_CODE:
  case QualifiedType::QT_PROTO:
    return Error(NameLoc, "there is no data of type '" + TypeName + "'");
  case QualifiedType::QT_STRUCT: {
    const StructInfo &Structure = *findStruct(Type.Name);
    if (Name.empty())
      return parseDirectiveStructValue(Structure, TypeName, NameLoc);
    return parseDirectiveNamedStructValue(Structure, TypeName, NameLoc, Name);
  }
  case QualifiedType::QT_RECORD: {
    const RecordInfo &Record = Records.find(Type.Name.lower())->second;
    if (Name.empty())
      return parseDirectiveValue(TypeName, Type.Size, &Record);
    return parseDirectiveNamedValue(Type.Name, Type.Size, Name, NameLoc,
                                    getNamedDebugType(Type.Name), &Record);
  }
  // ML.EXE: data of a TYPEDEF of REAL4, REAL8 or REAL10 takes a real number,
  // but stores an integer as such.
  case QualifiedType::QT_REAL:
  case QualifiedType::QT_INTEGRAL:
  case QualifiedType::QT_POINTER: {
    // (TBYTE, XMMWORD, ... have no directive of their own.)
    const bool ByTypedef = !TypeName.equals_insensitive(Type.Name);
    // ML.EXE: 'type -5' is an expression, without an operand to the left.
    if (StructInProgress.empty())
      IsSecondPassStatement = true;
    if (ByTypedef &&
        (getTok().is(AsmToken::Minus) || getTok().is(AsmToken::Plus)) &&
        peekTok().is(AsmToken::Real))
      return Error(getTok().getLoc(), "A2050:real or BCD number not allowed");
    if (ByTypedef && getTok().is(AsmToken::Minus))
      return Error(getTok().getLoc(), "A2016:expression expected");
    const SaveAndRestore Directive(DataDirective, Type.Name);
    const SaveAndRestore ByTypedefData(DataByTypedef, ByTypedef);
    if (Name.empty())
      return parseDirectiveValue(TypeName, Type.Size);
    return parseDirectiveNamedValue(TypeName, Type.Size, Name, NameLoc,
                                    Type.DebugType);
  }
  }
  llvm_unreachable("Unhandled type kind");
}

//===----------------------------------------------------------------------===//
// Procedures
//===----------------------------------------------------------------------===//

/// A language type; the 64-bit ML64.EXE has none.
std::optional<MasmLanguage> MasmParser::parseOptionalLanguage() {
  if (is64Bit() || getTok().isNot(AsmToken::Identifier))
    return std::nullopt;
  const auto Lang =
      StringSwitch<std::optional<MasmLanguage>>(getTok().getString())
          .CaseLower("c", ML_C)
          .CaseLower("syscall", ML_SYSCALL)
          .CaseLower("stdcall", ML_STDCALL)
          .CaseLower("pascal", ML_PASCAL)
          .CaseLower("fortran", ML_FORTRAN)
          .CaseLower("basic", ML_BASIC)
          .Default(std::nullopt);
  if (Lang)
    Lex();
  return Lang;
}

/// Give a PROC (with \p ParamBytes), PUBLIC or EXTERN symbol the name its
/// language type asks for.
void MasmParser::decorateName(MCSymbol *Sym, StringRef Name, MasmLanguage Lang,
                              std::optional<unsigned> ParamBytes) {
  std::string Upper;
  if (getContext().getMasmCaseMap() == MCContext::MasmCaseMap::All) {
    Upper = Name.upper();
    Name = Upper;
  }
  std::string Decorated;
  switch (Lang) {
  case ML_NONE:
  case ML_SYSCALL:
    Decorated = Name.str();
    break;
  case ML_C:
    Decorated = ("_" + Name).str();
    break;
  case ML_STDCALL:
    Decorated = ("_" + Name).str();
    if (ParamBytes)
      Decorated += "@" + std::to_string(*ParamBytes);
    break;
  case ML_PASCAL:
  case ML_FORTRAN:
  case ML_BASIC:
    Decorated = Name.upper();
    UpperCaseSymbols.insert(Sym);
    break;
  }
  if (Sym->getName() != Decorated)
    getContext().renameSymbol(*Sym, Decorated);
}

/// parseMasmModel
///  ::= memory-model ( , language | stack )*
bool MasmParser::parseMasmModel() {
  if (!is64Bit() && getTok().is(AsmToken::Identifier) &&
      getTok().getString().equals_insensitive("flat")) {
    ModelFlat = true;
    SegmentError[4] = SegmentError[5] = true;
  }
  if (!is64Bit())
    do {
      if (std::optional<MasmLanguage> Lang = parseOptionalLanguage())
        Language = *Lang;
      else if (getTok().isNot(AsmToken::EndOfStatement))
        Lex();
    } while (parseOptionalToken(AsmToken::Comma));
  while (getTok().isNot(AsmToken::EndOfStatement) &&
         getTok().isNot(AsmToken::Eof))
    Lex();
  return false;
}

bool MasmParser::parseMasmOption(StringRef Option, bool &Found) {
  if (Option.equals_insensitive("casemap")) {
    // ML.EXE: NONE, NOTPUBLIC and ALL; ML64.EXE: NONE and NOTPUBLIC.
    Found = true;
    if (getTok().isNot(AsmToken::Colon))
      return Error(getTok().getLoc(),
                   "A2008:syntax error : " +
                       getMasmTokenAt(getTok().getLoc().getPointer()));
    Lex();
    const AsmToken Value = getTok();
    std::optional<MCContext::MasmCaseMap> Map;
    if (Value.is(AsmToken::Identifier))
      Map = StringSwitch<std::optional<MCContext::MasmCaseMap>>(
                Value.getString().lower())
                .Case("none", MCContext::MasmCaseMap::None)
                .Case("notpublic", MCContext::MasmCaseMap::NotPublic)
                .Case("all", is64Bit() ? std::nullopt
                                       : std::optional(MCContext::MasmCaseMap::All))
                .Default(std::nullopt);
    if (!Map)
      return Error(Value.getLoc(),
                   "A2008:syntax error : " +
                       getMasmTokenAt(Value.getLoc().getPointer()));
    Lex();
    getContext().setMasmCaseMap(*Map);
    return false;
  }
  const bool IsPrologue = Option.equals_insensitive("prologue");
  const bool IsEpilogue = Option.equals_insensitive("epilogue");
  const bool IsLanguage = Option.equals_insensitive("language") && !is64Bit();
  const bool IsProc = Option.equals_insensitive("proc");
  Found = IsPrologue || IsEpilogue || IsLanguage || IsProc;
  if (!Found)
    return false;

  const SMLoc Loc = getTok().getLoc();
  if (parseToken(AsmToken::Colon))
    return Error(Loc, "expected ':' after OPTION " + Option.upper());
  if (IsLanguage) {
    std::optional<MasmLanguage> Lang = parseOptionalLanguage();
    if (!Lang)
      return TokError("expected a language type after OPTION LANGUAGE");
    Language = *Lang;
    return false;
  }
  StringRef Value;
  const SMLoc ValueLoc = getTok().getLoc();
  if (parseIdentifier(Value))
    return Error(ValueLoc, "expected a value after OPTION " + Option.upper());
  if (IsProc) {
    if (Value.equals_insensitive("public"))
      ProcVisibility = VisibilityPublic;
    else if (Value.equals_insensitive("private"))
      ProcVisibility = VisibilityPrivate;
    else if (Value.equals_insensitive("export"))
      ProcVisibility = VisibilityExport;
    else
      return Error(ValueLoc, "expected PUBLIC, PRIVATE or EXPORT");
    return false;
  }
  const bool IsDefault =
      Value.equals_insensitive(IsPrologue ? "prologuedef" : "epiloguedef");
  if (!IsDefault && !Value.equals_insensitive("none"))
    return Error(ValueLoc, "a macro as OPTION " + Option.upper() +
                               " is currently unsupported");
  (IsPrologue ? GeneratePrologue : GenerateEpilogue) = IsDefault;
  return false;
}

/// parseFrameVariable
///  ::= name [ ":" type ]                    for a parameter
///    | name [ "[" count "]" ] [ ":" type ]  for a LOCAL
/// Rounds \p V up to a multiple of \p A, also below zero (-7 to -4 by 4).
static int64_t alignUpSigned(int64_t V, uint64_t A) {
  return V >= 0 ? int64_t(alignTo(V, A)) : -int64_t(alignDown(-V, A));
}

bool MasmParser::parseFrameVariable(MasmProcedure &Proc, bool IsLocal) {
  FrameVariable V;
  const SMLoc Loc = getTok().getLoc();
  if (checkNotRegister())
    return true;
  if (parseOptionalLanguage())
    return Error(Loc, "a language type must precede the visibility");
  if (getTok().isNot(AsmToken::Identifier) || parseIdentifier(V.Name))
    return Error(Loc, IsLocal ? "expected the name of a local variable"
                              : "expected the name of a parameter");
  if (IsLocal && parseOptionalToken(AsmToken::LBrac)) {
    const SMLoc CountLoc = getTok().getLoc();
    int64_t Count;
    if (parseAbsoluteExpression(Count) ||
        parseToken(AsmToken::RBrac, "expected ']'"))
      return true;
    if (!isInt<31>(Count))
      return Error(CountLoc, "invalid number of elements");
    V.Count = Count;
    V.Length = Count < 0 ? 1 : Count;
  }

  V.Type.Name = "dword";
  V.Type.Size = 4;
  V.Type.DebugType = getDebugDataType(V.Type.Name);
  if (parseOptionalToken(AsmToken::Colon)) {
    const SMLoc TypeLoc = getTok().getLoc();
    if (!IsLocal && getTok().is(AsmToken::Integer))
      return Error(TypeLoc, "A2008:syntax error : integer");
    const bool Is32BitCodeType =
        !IsLocal && is64Bit() && getTok().is(AsmToken::Identifier) &&
        (getTok().getString().equals_insensitive("near32") ||
         getTok().getString().equals_insensitive("far32")) &&
        (peekTok().is(AsmToken::EndOfStatement) ||
         peekTok().is(AsmToken::Comma));
    // ML.EXE: a LOCAL of a code type is the address: NEAR16 2 bytes, FAR16 4.
    if (IsLocal && !is64Bit() && getTok().is(AsmToken::Identifier) &&
        (getTok().getString().equals_insensitive("near16") ||
         getTok().getString().equals_insensitive("far16"))) {
      V.Type = QualifiedType();
      V.Type.Kind = QualifiedType::QT_CODE;
      V.Type.Size =
          getTok().getString().equals_insensitive("near16") ? 2 : 4;
      Lex();
    } else if (!IsLocal && getTok().is(AsmToken::Identifier) &&
        getTok().getString().equals_insensitive("vararg")) {
      // (ML.EXE opens the procedure all the same; ML64.EXE has no language
      // types.)
      if (!is64Bit() && Proc.Language != ML_C && Proc.Language != ML_SYSCALL)
        printError(TypeLoc, "A2131:VARARG parameter requires C calling "
                            "convention");
      Lex();
      // (Not checked at the first parameter of a nested procedure.)
      // (ML.EXE goes on with the next one.)
      if (CheckFrameNames && getTok().is(AsmToken::Comma))
        printError(getTok().getLoc(), "VARARG must be the last parameter");
      V.Type = QualifiedType();
      V.IsVarArg = true;
    } else if (const bool UnknownName = [&] {
                 AsmTypeInfo Info;
                 return getTok().is(AsmToken::Identifier) &&
                        lookUpType(getTok().getString(), Info) &&
                        !isMasmCodeType(getTok().getString()) &&
                        !getTok().getString().equals_insensitive("ptr") &&
                        !getTok().getString().equals_insensitive("proto") &&
                        (peekTok().is(AsmToken::EndOfStatement) ||
                         peekTok().is(AsmToken::Comma));
               }();
               Is32BitCodeType || parseQualifiedType(V.Type)) {
      // ML.EXE: a parameter of an unknown type is one all the same.
      if (!IsLocal && (UnknownName || Is32BitCodeType)) {
        clearPendingErrors();
        printError(TypeLoc,
                   "A2006:undefined symbol : " + getTok().getString());
        printError(TypeLoc, "A2195:parameter or local cannot have void type");
        V.Type = QualifiedType();
        V.Type.Name = "dword";
        V.Type.Size = 4;
        V.Type.DebugType = getDebugDataType(V.Type.Name);
        Lex();
      } else if (UnknownName) {
        // ML.EXE: an unknown type is also none.
        return Error(TypeLoc,
                     "A2195:parameter or local cannot have void type");
      } else {
        return true;
      }
    } else if (V.Type.Kind == QualifiedType::QT_PROTO) {
      return Error(TypeLoc, "a variable cannot have this type");
    } else if (V.Type.Kind == QualifiedType::QT_CODE) {
      // ML.EXE: one of a code type holds the address (FAR: 6 bytes).
      V.Type.Size = V.Type.Far ? 6 : is64Bit() ? 8 : 4;
    }
  }

  const std::string Key = V.Name.lower();
  // ML.EXE: by the name as it was defined first.
  auto Earlier = Proc.VariablesByName.find(Key);
  if (Earlier != Proc.VariablesByName.end())
    return Error(Loc, "'" + Proc.Variables[Earlier->second].Name +
                          "' is already defined");
  if (CheckFrameNames && isNameTaken(V.Name))
    return Error(Loc, "'" + V.Name + "' is already defined");
  Proc.VariablesByName[Key] = Proc.Variables.size();
  Proc.Variables.push_back(V);
  return false;
}

/// parseDirectiveLocal
///  ::= "local" variable ( , variable )*
bool MasmParser::parseDirectiveLocal() {
  if (OpenProcs.empty() || !OpenProcs.back().InPrologue)
    return TokError("LOCAL must follow PROC, before any code");
  MasmProcedure &Proc = OpenProcs.back();
  // ML.EXE: at least one variable.
  if (getTok().is(AsmToken::EndOfStatement))
    return TokError("A2008:syntax error : in directive");
  bool First = true;
  do {
    if (!First)
      parseOptionalToken(AsmToken::EndOfStatement); // After a comma.
    First = false;
    const SMLoc Loc = getTok().getLoc();
    if (parseFrameVariable(Proc, /*IsLocal=*/true))
      return addErrorSuffix(" in LOCAL directive");
    // ML64.EXE aligns by the size of an element: by 4 bytes, by 2 if that
    // divides it but 4 does not, and an odd one not at all.
    FrameVariable &V = Proc.Variables.back();
    const unsigned Alignment = V.Type.Size % 4 ? (V.Type.Size % 2 ? 1 : 2) : 4;
    // (A negative count goes backwards; ML64.EXE rounds up there too.)
    const int64_t End =
        alignUpSigned(Proc.LocalBytes + int64_t(V.Type.Size) * V.Count,
                      V.Type.Size % 4 == 3 ? 4 : Alignment);
    if (!isInt<31>(End))
      return Error(Loc, "too many local variables");
    Proc.LocalBytes = End;
    V.Offset = -int64_t(End);
  } while (parseOptionalToken(AsmToken::Comma));
  if (parseEOL())
    return addErrorSuffix(" in LOCAL directive");
  return false;
}

static bool isUsableRegister(StringRef Name, bool Is64Bit) {
  if (Is64Bit)
    return StringSwitch<bool>(Name)
        .CasesLower({"rax", "rbx", "rcx", "rdx"}, true)
        .CasesLower({"rsi", "rdi", "rbp", "rsp"}, true)
        .CasesLower({"r8", "r9", "r10", "r11"}, true)
        .CasesLower({"r12", "r13", "r14", "r15"}, true)
        .Default(false);
  return StringSwitch<bool>(Name)
      .CasesLower({"eax", "ebx", "ecx", "edx"}, true)
      .CasesLower({"esi", "edi", "ebp", "esp"}, true)
      .CasesLower({"ds", "es", "fs", "gs"}, true)
      .Default(false);
}

/// parseMasmProc
///  ::= name "proc" [distance] [language] [visibility] [<prologuearg>]
///      ["frame"] ["uses" register+] [,] [parameter ( , parameter )*]
/// The name is the current token, "proc" has been consumed.
bool MasmParser::parseMasmProc(MasmProcInfo &Info, SMLoc Loc) {
  SawProc = true;
  MasmProcedure Proc;
  if (parseIdentifier(Proc.Name))
    return Error(Loc, "expected identifier for procedure");
  auto ParseWord = [&](StringRef Word) {
    if (getTok().isNot(AsmToken::Identifier) ||
        !getTok().getString().equals_insensitive(Word))
      return false;
    Lex();
    return true;
  };

  const SMLoc DistanceLoc = getTok().getLoc();
  const StringRef Distance = getTok().getString();
  // ML64.EXE: no distance.
  if (is64Bit() && getTok().is(AsmToken::Identifier) &&
      StringSwitch<bool>(Distance.lower())
          .Cases({"far", "far32", "near", "near32"}, true)
          .Default(false))
    return Error(DistanceLoc, "A2008:syntax error : " + Distance);
  if (ParseWord("far") || ParseWord("far32")) {
    Proc.Far = true;
  } else if (!ParseWord("near")) {
    ParseWord("near32");
  }
  Proc.Language = parseOptionalLanguage().value_or(Language);

  auto Visibility = ProcVisibility;
  bool VisibilityGiven = true;
  if (ParseWord("private"))
    Visibility = VisibilityPrivate;
  else if (ParseWord("public"))
    Visibility = VisibilityPublic;
  else if (ParseWord("export"))
    Visibility = VisibilityExport;
  else
    VisibilityGiven = false;
  if (getTok().is(AsmToken::Less) || getTok().is(AsmToken::LessGreater)) {
    // The argument of the prologue macro; the default one knows FORCEFRAME.
    std::string PrologueArg;
    if (getTok().is(AsmToken::LessGreater))
      Lex();
    else if (parseAngleBracketString(PrologueArg))
      return TokError("expected <prologuearg> in PROC directive");
    Proc.ForceFrame =
        StringRef(PrologueArg).trim().equals_insensitive("forceframe");
  }
  // ML.EXE: a language type after the visibility is a syntax error.
  auto IsLanguageWord = [&] {
    return getTok().is(AsmToken::Identifier) &&
           StringSwitch<bool>(getTok().getString().lower())
               .Cases({"c", "syscall", "stdcall", "pascal"}, true)
               .Cases({"fortran", "basic"}, true)
               .Default(false);
  };
  if (VisibilityGiven && IsLanguageWord())
    return TokError("A2008:syntax error : " + getTok().getString());
  // ML64.EXE: a language type, then a parameter, is a syntax error there.
  if (is64Bit() && IsLanguageWord() && peekTok().is(AsmToken::Identifier)) {
    Lex();
    return TokError("A2008:syntax error : " + getTok().getString());
  }
  Proc.UnwindFrame = ParseWord("frame");
  if (Proc.UnwindFrame && !is64Bit()) {
    // ML.EXE: FRAME means nothing; nothing may follow it.
    if (getTok().isNot(AsmToken::EndOfStatement))
      return TokError("unexpected token in PROC directive");
    Proc.UnwindFrame = false;
  }
  // The exception handler of the frame.
  StringRef Handler;
  if (Proc.UnwindFrame && parseOptionalToken(AsmToken::Colon)) {
    if (parseIdentifier(Handler))
      return TokError("expected the name of a parameter in PROC directive");
  }

  const SMLoc UsesLoc = getTok().getLoc();
  if (ParseWord("uses")) {
    (void)UsesLoc;
    if (Proc.UnwindFrame)
      return TokError("USES is not allowed with FRAME");
    while (getTok().is(AsmToken::Identifier)) {
      const StringRef Reg = getTok().getString();
      if (!isUsableRegister(Reg, is64Bit())) {
        // The parameters can follow without a comma.
        if (!Proc.UsedRegs.empty())
          break;
        return TokError("invalid register '" + Reg + "' in USES");
      }
      Proc.UsedRegs.push_back(Reg.lower());
      Lex();
    }
    if (Proc.UsedRegs.empty())
      return TokError("expected a register after USES");
  }

  const SMLoc ParamLoc = getTok().getLoc();
  if (parseOptionalToken(AsmToken::Comma))
    parseOptionalToken(AsmToken::EndOfStatement);
  // ML.EXE: a procedure with parameters is not nested. At its first
  // parameter: the type, the nesting, the name; it opens all the same,
  // without parameters.
  bool Nested = false;
  // (ML.EXE opens it without the parameters.)
  if (!is64Bit() && Proc.Language == ML_NONE &&
      getTok().isNot(AsmToken::EndOfStatement)) {
    printError(ParamLoc, "a procedure with parameters needs a language type");
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
  }
  if (!OpenProcs.empty() && getTok().isNot(AsmToken::EndOfStatement)) {
    Nested = true;
    bool Failed;
    {
      const SaveAndRestore NoNameCheck(CheckFrameNames, false);
      Failed = parseFrameVariable(Proc, /*IsLocal=*/false);
    }
    // ML.EXE: a syntax error on the line comes first (and then no A2144).
    if (!Failed && getTok().isNot(AsmToken::Comma) &&
        getTok().isNot(AsmToken::EndOfStatement))
      Failed = TokError("unexpected token in PROC directive");
    if (!Failed) {
      // (A name not in use stays its parameter.)
      printError(Loc, "A2144:cannot nest procedures");
      const StringRef Name = Proc.Variables.back().Name;
      if (isNameTaken(Name)) {
        printError(Loc, "A2005:symbol redefinition : " + Name);
        Proc.VariablesByName.erase(Name.lower());
        Proc.Variables.pop_back();
      } else {
        Proc.NumParams = 1;
      }
    }
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
    // (ML.EXE opens it after a wrong type or name, without parameters.)
    if (Failed && !opensAfterParameterError())
      return true;
    printPendingErrors();
  }
  if (getTok().isNot(AsmToken::EndOfStatement)) {
    do {
      if (Proc.NumParams)
        parseOptionalToken(AsmToken::EndOfStatement); // After a comma.
      if (parseFrameVariable(Proc, /*IsLocal=*/false)) {
        // ML.EXE: after a wrong type or name (not a syntax error) the
        // procedure opens all the same, with the parameters before it.
        addErrorSuffix(" in PROC directive");
        if (!opensAfterParameterError())
          return true;
        printPendingErrors();
        while (getTok().isNot(AsmToken::EndOfStatement) &&
               getTok().isNot(AsmToken::Eof))
          Lex();
        break;
      }
      ++Proc.NumParams;
    } while (parseOptionalToken(AsmToken::Comma));
    if (getTok().isNot(AsmToken::EndOfStatement))
      return TokError("unexpected token in PROC directive");
  }
  if (checkSymbolName(Proc.Name, Loc))
    return true;
  if (!Nested && !OpenProcs.empty() &&
      (Proc.NumParams || any_of(OpenProcs, [](const MasmProcedure &P) {
         return P.NumParams != 0;
       }))) {
    printError(Loc, "A2144:cannot nest procedures");
    Nested = true;
  }

  // Above the saved frame pointer and the return address. PASCAL, FORTRAN and
  // BASIC push from left to right. (ML64.EXE: the first one is at [rbp+16]; it
  // is not stored there.)
  const unsigned Slot = is64Bit() ? 8 : 4;
  const bool LastFirst = Proc.Language == ML_PASCAL ||
                         Proc.Language == ML_FORTRAN ||
                         Proc.Language == ML_BASIC;
  const unsigned Base = (Proc.Far ? 3 : 2) * Slot;
  for (unsigned I = 0; I != Proc.NumParams; ++I) {
    FrameVariable &V = Proc.Variables[LastFirst ? Proc.NumParams - 1 - I : I];
    V.Offset = Base + Proc.ParamBytes;
    Proc.ParamBytes += alignTo(V.Type.Size, Slot);
  }

  MCSymbol *Sym = getContext().parseSymbol(Proc.Name);
  decorateName(Sym, Proc.Name, Proc.Language, Proc.ParamBytes);
  auto PublicIt = PublicLanguages.find(Sym);
  // ML.EXE: at the PUBLIC, and the procedure opens all the same.
  if (!Nested && PublicIt != PublicLanguages.end() &&
      PublicIt->second != Proc.Language)
    printError(PublicLanguageLocs.lookup(Sym).isValid()
                   ? PublicLanguageLocs.lookup(Sym)
                   : Loc,
               "A2192:symbol language attribute conflict");
  ProcSymbols[Sym] = Proc.Language;
  MasmPrototype Prototype;
  Prototype.Language = Proc.Language;
  Prototype.Far = Proc.Far;
  for (const FrameVariable &V :
       ArrayRef(Proc.Variables).take_front(Proc.NumParams)) {
    FrameVariable &Param = Prototype.Params.emplace_back();
    Param.Name = V.Name;
    Param.Type = V.Type;
    Param.IsVarArg = V.IsVarArg;
  }
  // (ML.EXE opens the procedure all the same.)
  (void)setPrototype(Sym, std::move(Prototype), Proc.Name, Loc);
  Info.Name = Proc.Name;
  Info.Sym = Sym;
  Info.Frame = Proc.UnwindFrame;
  Info.Handler = Handler;
  Info.Private = Visibility == VisibilityPrivate;
  Info.Export = Visibility == VisibilityExport;
  NextProc = std::move(Proc);
  return false;
}

/// parseDirectiveAssume (ML.EXE)
///  ::= "assume" ( "nothing" | register ":" target ) { "," ... }
/// Only ERROR on a segment register matters to the object.
bool MasmParser::parseDirectiveAssume() {
  do {
    if (getTok().is(AsmToken::Identifier) &&
        getTok().getString().equals_insensitive("nothing")) {
      Lex();
      std::fill(std::begin(SegmentError), std::end(SegmentError), false);
      continue;
    }
    const SMLoc RegLoc = getTok().getLoc();
    StringRef Reg;
    if (parseIdentifier(Reg))
      return Error(RegLoc, "A2008:syntax error : " + getTok().getString());
    if (parseToken(AsmToken::Colon, "A2065:expected : :"))
      return true;
    const int Index = StringSwitch<int>(Reg.lower())
                          .Case("es", 0)
                          .Case("cs", 1)
                          .Case("ss", 2)
                          .Case("ds", 3)
                          .Case("fs", 4)
                          .Case("gs", 5)
                          .Default(-1);
    const bool IsError = getTok().is(AsmToken::Identifier) &&
                         getTok().getString().equals_insensitive("error");
    const bool IsNothing = getTok().is(AsmToken::Identifier) &&
                           getTok().getString().equals_insensitive("nothing");
    if (Index == 1) {
      if (!IsNothing && Warning(RegLoc, "A4004:cannot ASSUME CS"))
        return true;
    } else if (Index >= 0) {
      SegmentError[Index] = IsError;
    }
    // The target: NOTHING, ERROR, FLAT, a segment or a type.
    while (getTok().isNot(AsmToken::Comma) &&
           getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof))
      Lex();
  } while (parseOptionalToken(AsmToken::Comma));
  return parseEOL();
}

/// parseDirectiveInvoke (ML.EXE)
///  ::= "invoke" name { "," argument }
/// Pushes the arguments from the last one, calls, and for the C language
/// removes them again.
bool MasmParser::parseDirectiveInvoke(SMLoc Loc) {
  const SMLoc NameLoc = getTok().getLoc();
  StringRef Name;
  if (parseIdentifier(Name))
    return Error(NameLoc, "A2008:syntax error : invoke");
  SmallVector<StringRef, 8> Args;
  while (parseOptionalToken(AsmToken::Comma)) {
    const char *Start = getTok().getLoc().getPointer();
    const char *End = Start;
    int Depth = 0;
    while (getTok().isNot(AsmToken::EndOfStatement) &&
           getTok().isNot(AsmToken::Eof) &&
           !(Depth == 0 && getTok().is(AsmToken::Comma))) {
      if (getTok().is(AsmToken::LParen) || getTok().is(AsmToken::LBrac) ||
          getTok().is(AsmToken::Less))
        ++Depth;
      else if (getTok().is(AsmToken::RParen) || getTok().is(AsmToken::RBrac) ||
               getTok().is(AsmToken::Greater))
        --Depth;
      End = getTok().getEndLoc().getPointer();
      Lex();
    }
    Args.push_back(StringRef(Start, End - Start).trim());
  }
  const MCSymbol *Sym = getContext().lookupSymbol(Name);
  auto It = Sym ? SymbolPrototypes.find(Sym) : SymbolPrototypes.end();
  if (It == SymbolPrototypes.end())
    return Error(NameLoc, "A2190:INVOKE requires prototype for procedure");
  const MasmPrototype &Prototype = Prototypes[It->second];
  const bool HasVarArg =
      !Prototype.Params.empty() && Prototype.Params.back().IsVarArg;
  const size_t Fixed = Prototype.Params.size() - HasVarArg;
  if (Args.size() < Fixed || (!HasVarArg && Args.size() > Fixed))
    return Error(NameLoc, Args.size() < Fixed
                              ? "A2137:too few arguments to INVOKE"
                              : "A2136:too many arguments to INVOKE");

  auto RegisterSize = [](StringRef R) -> unsigned {
    return StringSwitch<unsigned>(R.lower())
        .Cases({"eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp"}, 4)
        .Cases({"ax", "bx", "cx", "dx", "si", "di", "bp", "sp"}, 2)
        .Cases({"al", "bl", "cl", "dl", "ah", "bh", "ch", "dh"}, 1)
        .Default(0);
  };
  std::vector<std::string> Lines;
  unsigned Bytes = 0;
  for (size_t I = Args.size(); I-- > 0;) {
    const StringRef Arg = Args[I];
    const unsigned Size =
        I < Fixed ? Prototype.Params[I].Type.Size : 4;
    Bytes += 4;
    if (Arg.size() > 5 && Arg.take_front(5).equals_insensitive("addr ")) {
      Lines.push_back(("push offset " + Arg.drop_front(5)).str());
      continue;
    }
    if (const unsigned RegSize = RegisterSize(Arg)) {
      if (RegSize == 4) {
        Lines.push_back(("push " + Arg).str());
      } else if (RegSize == 2) {
        Lines.push_back("sub esp, 2");
        Lines.push_back(("push " + Arg).str());
      } else {
        if (!Arg.equals_insensitive("al"))
          Lines.push_back(("mov al, " + Arg).str());
        Lines.push_back("push eax");
      }
      continue;
    }
    const AsmTypeInfo *Known = findKnownType(Arg);
    if (Known || Arg.contains('[')) {
      const unsigned MemSize = Known && Known->ElementSize ? Known->ElementSize
                                                           : Size;
      if (MemSize == 1) {
        Lines.push_back(("mov al, byte ptr " + Arg).str());
        Lines.push_back("push eax");
      } else if (MemSize == 2) {
        Lines.push_back("sub esp, 2");
        Lines.push_back(("push word ptr " + Arg).str());
      } else {
        Lines.push_back(("push dword ptr " + Arg).str());
      }
      continue;
    }
    if (Size == 8)
      return Error(Loc, "A2114:INVOKE argument type mismatch : argument : " +
                            Twine(I + 1));
    Lines.push_back(("push " + Arg).str());
  }
  Lines.push_back(("call " + Name).str());
  const bool CalleeCleanup =
      Prototype.Language == ML_STDCALL || Prototype.Language == ML_PASCAL ||
      Prototype.Language == ML_FORTRAN || Prototype.Language == ML_BASIC;
  if (!CalleeCleanup && Bytes)
    Lines.push_back("add esp, " + std::to_string(Bytes));
  emitDebugLine(Loc);
  if (emitGeneratedCode(Lines, Loc))
    return true;
  return parseEOL();
}

/// Assemble instructions that are not in the source. The current token stays
/// the current one.
bool MasmParser::emitGeneratedCode(ArrayRef<std::string> Lines, SMLoc Loc) {
  // The number at the end keeps the lexer from leaving the buffer.
  std::unique_ptr<MemoryBuffer> Text =
      MemoryBuffer::getMemBufferCopy(join(Lines, "\n") + "\n0", "<generated>");
  const char *Start = Text->getBufferStart();
  const unsigned ResumeBuffer = CurBuffer;
  const SMLoc ResumeLoc = getTok().getLoc();
  const unsigned Buffer = SrcMgr.AddNewSourceBuffer(std::move(Text), Loc);
  jumpToLoc(SMLoc::getFromPointer(Start), Buffer);
  Lexer.Lex();

  bool Failed = false;
  while (!Failed && getTok().isNot(AsmToken::Integer)) {
    const AsmToken ID = getTok();
    Lexer.Lex();
    SmallVector<std::unique_ptr<MCParsedAsmOperand>, 8> Operands;
    ParseInstructionInfo Info;
    unsigned Opcode;
    uint64_t ErrorInfo;
    Failed = getTargetParser().parseInstruction(Info, ID.getString(), ID,
                                                Operands) ||
             hasPendingError() ||
             getTargetParser().matchAndEmitInstruction(
                 ID.getLoc(), Opcode, Operands, Out, ErrorInfo,
                 /*MatchingInlineAsm=*/false);
    if (getTok().is(AsmToken::EndOfStatement))
      Lexer.Lex();
  }

  jumpToLoc(ResumeLoc, ResumeBuffer, EndStatementAtEOFStack.back());
  Lexer.Lex();
  return Failed;
}

static std::string getHexLiteral(uint64_t Value) {
  // Independent of .RADIX.
  return "0" + utohexstr(Value, /*LowerCase=*/true) + "h";
}

/// Something that ends the prologue of a procedure follows: an instruction or
/// a 'name:' label. Generate what ML.EXE does for PROLOGUEDEF.
bool MasmParser::emitPrologue(SMLoc Loc) {
  if (OpenProcs.empty() || !OpenProcs.back().InPrologue)
    return false;
  MasmProcedure &Proc = OpenProcs.back();
  Proc.InPrologue = false;
  // ML64.EXE leaves the prologue of a PROC FRAME to the source.
  if (!GeneratePrologue || Proc.UnwindFrame)
    return false;

  SmallVector<std::string, 8> Lines;
  if (Proc.hasFrame()) {
    Lines.push_back(is64Bit() ? "push rbp" : "push ebp");
    // (8B EC, as ML.EXE: the reg <- r/m form.)
    Lines.push_back(is64Bit() ? "{load} mov rbp, rsp" : "{load} mov ebp, esp");
    // (Negative counts can leave less than nothing: ADD of the rest.)
    if (const int64_t Frame =
            alignUpSigned(Proc.LocalBytes, is64Bit() ? 8 : 4))
      Lines.push_back((is64Bit() ? "add rsp, " : "add esp, ") +
                      std::string(Frame > 0 ? "-" : "") +
                      getHexLiteral(Frame > 0 ? Frame : -Frame));
  }
  for (const std::string &Reg : Proc.UsedRegs)
    Lines.push_back("push " + Reg);
  if (Lines.empty())
    return false;
  // The debug information is at the line of PROC already.
  if (emitGeneratedCode(Lines, Loc))
    return true;
  noteMasmProcPrologEnd();
  return false;
}

/// RET, IRET and IRETD in a procedure with a frame, saved registers or a FAR
/// return: generate what ML.EXE does for EPILOGUEDEF. RETN and RETF are as
/// written. \p Done is false if there is nothing to add.
bool MasmParser::parseReturn(StringRef Mnemonic, SMLoc Loc, bool &Done) {
  Done = false;
  if (OpenProcs.empty())
    return false;
  const MasmProcedure &Proc = OpenProcs.back();
  const bool BugCompat = getContext().getTargetOptions().X86MasmBugCompat;

  // ML64.EXE drops a REP prefix.
  const bool HasRep = StringSwitch<bool>(Mnemonic)
                          .Cases({"rep", "repe", "repz"}, true)
                          .Cases({"repne", "repnz"}, true)
                          .Default(false) &&
                      getTok().is(AsmToken::Identifier) &&
                      getTok().getString().equals_insensitive("ret");
  const bool IsRet = HasRep || Mnemonic == "ret";
  if (!IsRet && Mnemonic != "iret" && Mnemonic != "iretd" &&
      Mnemonic != "iretq")
    return false;

  SmallVector<std::string, 8> Lines;
  if (Proc.UnwindFrame) {
    // ML64-BUG(FRAME-RET): no code at all for RET and IRET in a PROC FRAME
    // with parameters or LOCALs.
    if (!BugCompat || !Proc.hasFrame())
      return false;
  } else if (GenerateEpilogue) {
    for (const std::string &Reg : llvm::reverse(Proc.UsedRegs))
      Lines.push_back("pop " + Reg);
    if (Proc.hasFrame())
      Lines.push_back("leave");
  }
  if (Lines.empty() && !Proc.UnwindFrame && !(Proc.Far && IsRet))
    return false;

  Done = true;
  if (HasRep)
    Lex();
  std::string Return = Mnemonic.str();
  if (IsRet) {
    Return = Proc.Far ? "retf" : "ret";
    uint64_t PopBytes =
        GenerateEpilogue && Proc.isCalleeCleanup() ? Proc.ParamBytes : 0;
    if (getTok().isNot(AsmToken::EndOfStatement)) {
      const SMLoc OperandLoc = getTok().getLoc();
      if (getTok().is(AsmToken::Identifier) &&
          isMasmExternalConstant(getTok().getString()))
        return Error(OperandLoc, "A2070:invalid instruction operands");
      int64_t Value;
      if (parseAbsoluteExpression(Value))
        return true;
      if (!isUInt<16>(Value))
        return Error(OperandLoc,
                     "A2024:invalid operand size for instruction");
      PopBytes = Value;
    }
    if (PopBytes)
      Return += " " + getHexLiteral(PopBytes);
  } else if (Mnemonic == "iretq" && BugCompat) {
    Return = "ret"; // ML64-BUG(FRAME-IRETQ)
  }
  if (getTok().isNot(AsmToken::EndOfStatement))
    return TokError("unexpected token in argument list");
  if (Proc.UnwindFrame)
    return false;
  Lines.push_back(Return);
  emitDebugLine(Loc);
  return emitGeneratedCode(Lines, Loc);
}

/// The symbol for the label 'name:', whose name stands for \p Sym now. In a
/// procedure the label is local to it.
MCSymbol *MasmParser::scopeLabel(MCSymbol *Sym, StringRef Name) {
  if (OpenProcs.empty() || !Sym->isUndefined() || Sym->isVariable() ||
      static_cast<MCSymbolCOFF *>(Sym)->isExternal())
    return Sym;
  MasmProcedure &Proc = OpenProcs.back();
  if (any_of(Proc.Labels, [&](auto &L) { return L.first == Sym; })) {
    LocalLabels[Name] = SMLoc::getFromPointer(Name.data());
    return Sym;
  }
  MCSymbol *Outer = nullptr;
  if (OutsideRefs.count(Sym)) {
    // The earlier references are to a global label or procedure yet to come.
    // If this procedure has references too, they share the symbol: without a
    // first pass it is too late to tell them apart, so the label stays global.
    if (Proc.ForwardRefs.count(Sym))
      return Sym;
    Outer = getContext().rebindSymbolName(Name, nullptr);
    Sym = getContext().parseSymbol(Name);
  }
  Proc.Labels.emplace_back(Sym, Outer);
  LocalLabels.try_emplace(Name, SMLoc::getFromPointer(Name.data()));
  return Sym;
}

/// A statement at \p Loc refers to \p Sym by \p Name.
void MasmParser::noteReferenceAt(MCSymbol *Sym, StringRef Name, SMLoc Loc) {
  // ('?' is no value, '$' the location counter: no names either.)
  if (IsFirstPass || Sym->isTemporary() || Name == "?" || Name == "$")
    return;
  // (In a macro, the line that calls it.)
  if (!ActiveMacros.empty())
    Loc = ActiveMacros.front()->InstantiationLoc;
  auto &Ref = SymbolRefs[Sym];
  if (Ref.first.empty())
    Ref.first = Name.str();
  if (CurrentInstruction)
    InstructionRefs.push_back({Sym, Name.str()});
  if (Ref.second.empty() ||
      Ref.second.back().Instruction != CurrentInstruction ||
      SrcMgr.getLineAndColumn(Ref.second.back().Loc).first !=
          SrcMgr.getLineAndColumn(Loc).first ||
      SrcMgr.FindBufferContainingLoc(Ref.second.back().Loc) !=
          SrcMgr.FindBufferContainingLoc(Loc))
    Ref.second.push_back({Loc, CurrentInstruction, NumSymbolRefs++});
}

/// An expression refers to \p Sym.
void MasmParser::noteReference(MCSymbol *Sym) {
  if (!Sym->isUndefined() || Sym->isVariable())
    return;
  if (OpenProcs.empty())
    OutsideRefs.insert(Sym);
  else
    OpenProcs.back().ForwardRefs.insert(Sym);
}

bool MasmParser::parseMSInlineAsm(
    std::string &AsmString, unsigned &NumOutputs, unsigned &NumInputs,
    SmallVectorImpl<std::pair<void *, bool>> &OpDecls,
    SmallVectorImpl<std::string> &Constraints,
    SmallVectorImpl<std::string> &Clobbers, const MCInstrInfo *MII,
    MCInstPrinter *IP, MCAsmParserSemaCallback &SI) {
  SmallVector<void *, 4> InputDecls;
  SmallVector<void *, 4> OutputDecls;
  SmallVector<bool, 4> InputDeclsAddressOf;
  SmallVector<bool, 4> OutputDeclsAddressOf;
  SmallVector<std::string, 4> InputConstraints;
  SmallVector<std::string, 4> OutputConstraints;
  SmallVector<MCRegister, 4> ClobberRegs;

  SmallVector<AsmRewrite, 4> AsmStrRewrites;

  // Prime the lexer.
  Lex();

  // While we have input, parse each statement.
  unsigned InputIdx = 0;
  unsigned OutputIdx = 0;
  while (getLexer().isNot(AsmToken::Eof)) {
    // Parse curly braces marking block start/end.
    if (parseCurlyBlockScope(AsmStrRewrites))
      continue;

    ParseStatementInfo Info(&AsmStrRewrites);
    bool StatementErr = parseStatement(Info, &SI);

    if (StatementErr || Info.ParseError) {
      // Emit pending errors if any exist.
      printPendingErrors();
      return true;
    }

    // No pending error should exist here.
    assert(!hasPendingError() && "unexpected error from parseStatement");

    if (Info.Opcode == ~0U)
      continue;

    const MCInstrDesc &Desc = MII->get(Info.Opcode);

    // Build the list of clobbers, outputs and inputs.
    for (unsigned i = 1, e = Info.ParsedOperands.size(); i != e; ++i) {
      MCParsedAsmOperand &Operand = *Info.ParsedOperands[i];

      // Register operand.
      if (Operand.isReg() && !Operand.needAddressOf() &&
          !getTargetParser().omitRegisterFromClobberLists(Operand.getReg())) {
        unsigned NumDefs = Desc.getNumDefs();
        // Clobber.
        if (NumDefs && Operand.getMCOperandNum() < NumDefs)
          ClobberRegs.push_back(Operand.getReg());
        continue;
      }

      // Expr/Input or Output.
      StringRef SymName = Operand.getSymName();
      if (SymName.empty())
        continue;

      void *OpDecl = Operand.getOpDecl();
      if (!OpDecl)
        continue;

      StringRef Constraint = Operand.getConstraint();
      if (Operand.isImm()) {
        // Offset as immediate.
        if (Operand.isOffsetOfLocal())
          Constraint = "r";
        else
          Constraint = "i";
      }

      // An immediate is never stored to: push mayStore, its operand is read.
      bool isOutput = (i == 1) && Desc.mayStore() && !Operand.isImm();
      SMLoc Start = SMLoc::getFromPointer(SymName.data());
      if (isOutput) {
        ++InputIdx;
        OutputDecls.push_back(OpDecl);
        OutputDeclsAddressOf.push_back(Operand.needAddressOf());
        OutputConstraints.push_back(("=" + Constraint).str());
        AsmStrRewrites.emplace_back(AOK_Output, Start, SymName.size());
      } else {
        InputDecls.push_back(OpDecl);
        InputDeclsAddressOf.push_back(Operand.needAddressOf());
        InputConstraints.push_back(Constraint.str());
        if (Desc.operands()[i - 1].isBranchTarget())
          AsmStrRewrites.emplace_back(AOK_CallInput, Start, SymName.size());
        else
          AsmStrRewrites.emplace_back(AOK_Input, Start, SymName.size());
      }
    }

    // Consider implicit defs to be clobbers.  Think of cpuid and push.
    llvm::append_range(ClobberRegs, Desc.implicit_defs());
  }

  // Set the number of Outputs and Inputs.
  NumOutputs = OutputDecls.size();
  NumInputs = InputDecls.size();

  // Set the unique clobbers.
  array_pod_sort(ClobberRegs.begin(), ClobberRegs.end());
  ClobberRegs.erase(llvm::unique(ClobberRegs), ClobberRegs.end());
  Clobbers.assign(ClobberRegs.size(), std::string());
  for (unsigned I = 0, E = ClobberRegs.size(); I != E; ++I) {
    raw_string_ostream OS(Clobbers[I]);
    IP->printRegName(OS, ClobberRegs[I]);
  }

  // Merge the various outputs and inputs.  Output are expected first.
  if (NumOutputs || NumInputs) {
    unsigned NumExprs = NumOutputs + NumInputs;
    OpDecls.resize(NumExprs);
    Constraints.resize(NumExprs);
    for (unsigned i = 0; i < NumOutputs; ++i) {
      OpDecls[i] = std::make_pair(OutputDecls[i], OutputDeclsAddressOf[i]);
      Constraints[i] = OutputConstraints[i];
    }
    for (unsigned i = 0, j = NumOutputs; i < NumInputs; ++i, ++j) {
      OpDecls[j] = std::make_pair(InputDecls[i], InputDeclsAddressOf[i]);
      Constraints[j] = InputConstraints[i];
    }
  }

  // Build the IR assembly string.
  std::string AsmStringIR;
  raw_string_ostream OS(AsmStringIR);
  StringRef ASMString =
      SrcMgr.getMemoryBuffer(SrcMgr.getMainFileID())->getBuffer();
  const char *AsmStart = ASMString.begin();
  const char *AsmEnd = ASMString.end();
  array_pod_sort(AsmStrRewrites.begin(), AsmStrRewrites.end(), rewritesSort);
  for (auto I = AsmStrRewrites.begin(), E = AsmStrRewrites.end(); I != E; ++I) {
    const AsmRewrite &AR = *I;
    // Check if this has already been covered by another rewrite...
    if (AR.Done)
      continue;
    AsmRewriteKind Kind = AR.Kind;

    const char *Loc = AR.Loc.getPointer();
    assert(Loc >= AsmStart && "Expected Loc to be at or after Start!");

    // Emit everything up to the immediate/expression.
    if (unsigned Len = Loc - AsmStart)
      OS << StringRef(AsmStart, Len);

    // Skip the original expression.
    if (Kind == AOK_Skip) {
      AsmStart = Loc + AR.Len;
      continue;
    }

    unsigned AdditionalSkip = 0;
    // Rewrite expressions in $N notation.
    switch (Kind) {
    default:
      break;
    case AOK_IntelExpr:
      assert(AR.IntelExp.isValid() && "cannot write invalid intel expression");
      if (AR.IntelExp.NeedBracs)
        OS << "[";
      if (AR.IntelExp.hasBaseReg())
        OS << AR.IntelExp.BaseReg;
      if (AR.IntelExp.hasIndexReg())
        OS << (AR.IntelExp.hasBaseReg() ? " + " : "")
           << AR.IntelExp.IndexReg;
      if (AR.IntelExp.Scale > 1)
        OS << " * $$" << AR.IntelExp.Scale;
      if (AR.IntelExp.hasOffset()) {
        if (AR.IntelExp.hasRegs())
          OS << " + ";
        // Fuse this rewrite with a rewrite of the offset name, if present.
        StringRef OffsetName = AR.IntelExp.OffsetName;
        SMLoc OffsetLoc = SMLoc::getFromPointer(AR.IntelExp.OffsetName.data());
        size_t OffsetLen = OffsetName.size();
        auto rewrite_it = std::find_if(
            I, AsmStrRewrites.end(), [&](const AsmRewrite &FusingAR) {
              return FusingAR.Loc == OffsetLoc && FusingAR.Len == OffsetLen &&
                     (FusingAR.Kind == AOK_Input ||
                      FusingAR.Kind == AOK_CallInput);
            });
        if (rewrite_it == AsmStrRewrites.end()) {
          OS << "offset " << OffsetName;
        } else if (rewrite_it->Kind == AOK_CallInput) {
          OS << "${" << InputIdx++ << ":P}";
          rewrite_it->Done = true;
        } else {
          OS << '$' << InputIdx++;
          rewrite_it->Done = true;
        }
      }
      if (AR.IntelExp.Imm || AR.IntelExp.emitImm())
        OS << (AR.IntelExp.emitImm() ? "$$" : " + $$") << AR.IntelExp.Imm;
      if (AR.IntelExp.NeedBracs)
        OS << "]";
      break;
    case AOK_Label:
      OS << Ctx.getAsmInfo().getInternalSymbolPrefix() << AR.Label;
      break;
    case AOK_Input:
      OS << '$' << InputIdx++;
      break;
    case AOK_CallInput:
      OS << "${" << InputIdx++ << ":P}";
      break;
    case AOK_Output:
      OS << '$' << OutputIdx++;
      break;
    case AOK_SizeDirective:
      switch (AR.Val) {
      default: break;
      case 8:  OS << "byte ptr "; break;
      case 16: OS << "word ptr "; break;
      case 32: OS << "dword ptr "; break;
      case 64: OS << "qword ptr "; break;
      case 80: OS << "xword ptr "; break;
      case 128: OS << "xmmword ptr "; break;
      case 256: OS << "ymmword ptr "; break;
      }
      break;
    case AOK_Emit:
      OS << ".byte";
      break;
    case AOK_Align: {
      // MS alignment directives are measured in bytes. If the native assembler
      // measures alignment in bytes, we can pass it straight through.
      OS << ".align";
      if (getContext().getAsmInfo().getAlignmentIsInBytes())
        break;

      // Alignment is in log2 form, so print that instead and skip the original
      // immediate.
      unsigned Val = AR.Val;
      OS << ' ' << Val;
      assert(Val < 10 && "Expected alignment less then 2^10.");
      AdditionalSkip = (Val < 4) ? 2 : Val < 7 ? 3 : 4;
      break;
    }
    case AOK_EVEN:
      OS << ".even";
      break;
    case AOK_EndOfStatement:
      OS << "\n\t";
      break;
    }

    // Skip the original expression.
    AsmStart = Loc + AR.Len + AdditionalSkip;
  }

  // Emit the remainder of the asm string.
  if (AsmStart != AsmEnd)
    OS << StringRef(AsmStart, AsmEnd - AsmStart);

  AsmString = OS.str();
  return false;
}

void MasmParser::initializeBuiltinSymbolMaps() {
  // Numeric built-ins (supported in all versions)
  BuiltinSymbolMap["@version"] = BI_VERSION;
  BuiltinSymbolMap["@line"] = BI_LINE;
  BuiltinSymbolMap["@unwindversion"] = BI_UNWINDVERSION;

  // Text built-ins (supported in all versions)
  BuiltinSymbolMap["@date"] = BI_DATE;
  BuiltinSymbolMap["@time"] = BI_TIME;
  BuiltinSymbolMap["@filecur"] = BI_FILECUR;
  BuiltinSymbolMap["@filename"] = BI_FILENAME;
  BuiltinSymbolMap["@curseg"] = BI_CURSEG;

  // Function built-ins (supported in all versions)
  BuiltinFunctionMap["@catstr"] = BI_CATSTR;
  BuiltinFunctionMap["@substr"] = BI_SUBSTR;
  BuiltinFunctionMap["@sizestr"] = BI_SIZESTR;
  BuiltinFunctionMap["@instr"] = BI_INSTR;

  // Some built-ins exist only for MASM32 (32-bit x86)
  if (getContext().getSubtargetInfo()->getTargetTriple().getArch() ==
      Triple::x86) {
    // Numeric built-ins
    // BuiltinSymbolMap["@cpu"] = BI_CPU;
    // BuiltinSymbolMap["@interface"] = BI_INTERFACE;
    // BuiltinSymbolMap["@wordsize"] = BI_WORDSIZE;
    // BuiltinSymbolMap["@codesize"] = BI_CODESIZE;
    // BuiltinSymbolMap["@datasize"] = BI_DATASIZE;
    // BuiltinSymbolMap["@model"] = BI_MODEL;

    // Text built-ins
    // BuiltinSymbolMap["@code"] = BI_CODE;
    // BuiltinSymbolMap["@data"] = BI_DATA;
    // BuiltinSymbolMap["@fardata?"] = BI_FARDATA;
    // BuiltinSymbolMap["@stack"] = BI_STACK;
  }
}

const MCExpr *MasmParser::evaluateBuiltinValue(BuiltinSymbol Symbol,
                                               SMLoc StartLoc) {
  switch (Symbol) {
  default:
    return nullptr;
  case BI_VERSION:
    // Match a recent version of ML.EXE.
    return MCConstantExpr::create(1427, getContext());
  case BI_LINE: {
    int64_t Line;
    if (ActiveMacros.empty())
      Line = SrcMgr.FindLineNumber(StartLoc, CurBuffer);
    else
      Line = SrcMgr.FindLineNumber(ActiveMacros.front()->InstantiationLoc,
                                   ActiveMacros.front()->ExitBuffer);
    return MCConstantExpr::create(Line, getContext());
  }
  case BI_UNWINDVERSION:
    return MCConstantExpr::create(getStreamer().getDefaultWinCFIUnwindVersion(),
                                  getContext());
  }
  llvm_unreachable("unhandled built-in symbol");
}

std::optional<std::string>
MasmParser::evaluateBuiltinTextMacro(BuiltinSymbol Symbol, SMLoc StartLoc) {
  switch (Symbol) {
  default:
    return {};
  case BI_DATE: {
    // Current local date, formatted MM/DD/YY
    char TmpBuffer[sizeof("mm/dd/yy")];
    const size_t Len = strftime(TmpBuffer, sizeof(TmpBuffer), "%D", &TM);
    return std::string(TmpBuffer, Len);
  }
  case BI_TIME: {
    // Current local time, formatted HH:MM:SS (24-hour clock)
    char TmpBuffer[sizeof("hh:mm:ss")];
    const size_t Len = strftime(TmpBuffer, sizeof(TmpBuffer), "%T", &TM);
    return std::string(TmpBuffer, Len);
  }
  case BI_FILECUR:
    return SrcMgr
        .getMemoryBuffer(
            ActiveMacros.empty() ? CurBuffer : ActiveMacros.front()->ExitBuffer)
        ->getBufferIdentifier()
        .str();
  case BI_FILENAME:
    return sys::path::stem(SrcMgr.getMemoryBuffer(SrcMgr.getMainFileID())
                               ->getBufferIdentifier())
        .upper();
  case BI_CURSEG:
    // Empty before the first segment, as in ml64.
    if (const MCSection *Section = getStreamer().getCurrentSection().first)
      return Section->getName().str();
    return std::string();
  }
  llvm_unreachable("unhandled built-in symbol");
}

/// Parse an argument of a built-in macro function that is a number, or empty.
bool MasmParser::parseFunctionNumber(std::optional<int64_t> &Value) {
  if (getTok().is(AsmToken::Comma) || getTok().is(AsmToken::RParen))
    return false;
  while (getTok().is(AsmToken::Identifier) && !expandMacros())
    ;
  return parseAbsoluteExpression(Value.emplace());
}

/// Evaluate a built-in macro function; '(' is the current token, and then the
/// matching ')', which ends at \p EndLoc. What follows has not been read, so as
/// not to expand it.
bool MasmParser::evaluateBuiltinMacroFunction(BuiltinFunction Function,
                                              StringRef Name, std::string &Res,
                                              SMLoc &EndLoc) {
  const SMLoc Loc = getTok().getLoc();
  if (getTok().isNot(AsmToken::LParen))
    return TokError("invoking macro function '" + Name +
                    "' requires arguments in parentheses");
  // Nested functions do not use up the stack.
  SaveAndRestore<unsigned> Depth(FunctionDepth, FunctionDepth + 1);
  if (FunctionDepth > AsmMacroMaxNestingDepth)
    return TokError("macro functions are nested too deeply");
  SaveAndRestore<unsigned> ParenLevel(ArgumentParenLevel, 0);
  Lex(DoNotExpandMacros);

  // ML64.EXE: a number has a '0' before the digits, so that 0Ah is one.
  auto NextArgument = [&] {
    if (getTok().isNot(AsmToken::Comma))
      return false;
    Lex(DoNotExpandMacros);
    return true;
  };
  std::string Text;
  std::optional<int64_t> Start, Length;
  switch (Function) {
  default:
    llvm_unreachable("unhandled built-in function");
  case BI_CATSTR:
    do {
      if (parseMacroArgument(Text, AsmToken::RParen))
        return true;
      Res += Text;
    } while (NextArgument());
    break;
  case BI_SIZESTR:
    if (parseMacroArgument(Text, AsmToken::RParen))
      return true;
    Res = "0" + toString(APInt(64, Text.size()),
                         getLexer().getMasmDefaultRadix(), /*Signed=*/false);
    break;
  case BI_SUBSTR:
    if (parseMacroArgument(Res, AsmToken::RParen) ||
        (NextArgument() && (parseFunctionNumber(Start) ||
                            (NextArgument() && parseFunctionNumber(Length)))) ||
        cutText(Res, Start, Length, Loc))
      return true;
    break;
  case BI_INSTR: {
    std::string Pattern;
    if (parseFunctionNumber(Start) ||
        (NextArgument() && parseMacroArgument(Text, AsmToken::RParen)) ||
        (NextArgument() && parseMacroArgument(Pattern, AsmToken::RParen)))
      return true;
    if (Start.value_or(1) < 0 || Start.value_or(1) > int64_t(Text.size()))
      return Error(Loc, "position is not in the text");
    // ML64.EXE: there is nothing at 0.
    const size_t Found = Pattern.empty() || Start == 0
                             ? std::string::npos
                             : Text.find(Pattern, Start.value_or(1) - 1);
    Res = "0" + toString(APInt(64, Found == std::string::npos ? 0 : Found + 1),
                         getLexer().getMasmDefaultRadix(), /*Signed=*/false);
    break;
  }
  }
  if (getTok().isNot(AsmToken::RParen))
    return TokError("expected ')' after the arguments of '" + Name + "'");
  EndLoc = getTok().getEndLoc();
  return false;
}

/// Create an MCAsmParser instance.
std::string llvm::getMasmErrorMessage(const SMDiagnostic &Diag, bool Is64Bit) {
  const char *Begin = nullptr;
  if (Diag.getSourceMgr() && Diag.getLoc().isValid())
    if (unsigned Buf =
            Diag.getSourceMgr()->FindBufferContainingLoc(Diag.getLoc()))
      Begin = Diag.getSourceMgr()->getMemoryBuffer(Buf)->getBufferStart();
  return getMasmErrorText(Diag.getMessage(), Is64Bit,
                          Diag.getLoc().isValid() ? Diag.getLoc().getPointer()
                                                  : nullptr,
                          Begin);
}

MCAsmParser *llvm::createMCMasmParser(SourceMgr &SM, MCContext &C,
                                      MCStreamer &Out, const MCAsmInfo &MAI,
                                      struct tm TM, unsigned CB) {
  return new MasmParser(SM, C, Out, MAI, TM, CB);
}
