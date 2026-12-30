//===-- X86AsmParser.cpp - Parse X86 assembly to MCInst instructions ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/X86BaseInfo.h"
#include "MCTargetDesc/X86EncodingOptimization.h"
#include "MCTargetDesc/X86IntelInstPrinter.h"
#include "MCTargetDesc/X86MCAsmInfo.h"
#include "MCTargetDesc/X86MCExpr.h"
#include "MCTargetDesc/X86MCTargetDesc.h"
#include "MCTargetDesc/X86MasmEncoding.h"
#include "MCTargetDesc/X86TargetStreamer.h"
#include "TargetInfo/X86TargetInfo.h"
#include "X86Operand.h"
#include "X86RegisterInfo.h"
#include "llvm-c/Visibility.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/ADT/Twine.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstBuilder.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCParser/MasmConstant.h"
#include "llvm/MC/MCRegister.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSection.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCSymbolCOFF.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cstdint>
#include <memory>

using namespace llvm;

static cl::opt<bool> LVIInlineAsmHardening(
    "x86-experimental-lvi-inline-asm-hardening",
    cl::desc("Harden inline assembly code that may be vulnerable to Load Value"
             " Injection (LVI). This feature is experimental."), cl::Hidden);

static bool checkScale(unsigned Scale, StringRef &ErrMsg) {
  if (Scale != 1 && Scale != 2 && Scale != 4 && Scale != 8) {
    ErrMsg = "scale factor in address must be 1, 2, 4 or 8";
    return true;
  }
  return false;
}

namespace {

// Including the generated SSE2AVX compression tables.
#define GET_X86_SSE2AVX_TABLE
#include "X86GenInstrMapping.inc"

static const char OpPrecedence[] = {
    0,  // IC_OR
    1,  // IC_XOR
    2,  // IC_AND
    4,  // IC_LSHIFT
    4,  // IC_RSHIFT
    5,  // IC_PLUS
    5,  // IC_MINUS
    6,  // IC_MULTIPLY
    6,  // IC_DIVIDE
    6,  // IC_MOD
    7,  // IC_NOT
    8,  // IC_NEG
    9,  // IC_RPAREN
    10, // IC_LPAREN
    0,  // IC_IMM
    0   // IC_REGISTER
};

class X86AsmParser : public MCTargetAsmParser {
  ParseInstructionInfo *InstInfo;
  bool Code16GCC;
  unsigned ForcedDataPrefix = 0;
  // X86MasmEncoding, 'xlat byte ptr seg:[(e)bx]': the prefixes ML64.EXE keeps
  // (67 for a non-default address size, then the segment override).
  MCRegister MasmXlatSeg;
  bool MasmXlatAdSize = false;
  // X86MasmEncoding: name of the 'name:' label taken as an address constant
  // in this instruction (parseIntelOperand), checked in emitInstruction.
  StringRef MasmLabelImm;
  // X86MasmEncoding: 'mov r32/r64, name' with name not yet defined (no PTR):
  // tagged IP_MASM_FWD_LABEL for the backend.
  bool MasmFwdLabelMov = false;
  /// 'jmp NEAR PTR label': no short branch.
  bool MasmNearBranch = false;
  /// MASM PUSHW and PUSHD: the size of the push (16 or 32), else 0.
  unsigned MasmPushSize = 0;
  /// The mnemonic of the instruction being parsed, without a prefix (MASM).
  std::string MasmMnemonic;

  bool MasmLock = false;      ///< The instruction has a LOCK prefix.
  bool MasmBroadcast = false; ///< Its memory operand is 'type BCST'.
  unsigned MasmOperandIndex = 0; ///< The operand being parsed, from 1.
  /// THIS: the labels made so far.
  unsigned MasmThisCount = 0;
  bool MasmSeen32BitAddress = false;

  enum OpcodePrefix {
    OpcodePrefix_Default,
    OpcodePrefix_REX,
    OpcodePrefix_REX2,
    OpcodePrefix_VEX,
    OpcodePrefix_VEX2,
    OpcodePrefix_VEX3,
    OpcodePrefix_EVEX,
  };

  OpcodePrefix ForcedOpcodePrefix = OpcodePrefix_Default;

  enum DispEncoding {
    DispEncoding_Default,
    DispEncoding_Disp8,
    DispEncoding_Disp32,
  };

  DispEncoding ForcedDispEncoding = DispEncoding_Default;

  // GNU as {load} / {store}: for a reg,reg instruction that has both a
  // MRMSrcReg ("load", reg <- r/m) and a MRMDestReg ("store", r/m <- reg)
  // encoding, pick that form (xor eax, eax: {load} 33 c0, default/{store}
  // 31 c0; movaps xmm0, xmm1: default/{load} 0f 28 c1, {store} 0f 29 c8).
  enum OpcodeForm {
    OpcodeForm_Default,
    OpcodeForm_Load,
    OpcodeForm_Store,
  };

  OpcodeForm ForcedOpcodeForm = OpcodeForm_Default;

  // Does this instruction use apx extended register?
  bool UseApxExtendedReg = false;
  // Is this instruction explicitly required not to update flags?
  bool ForcedNoFlag = false;

private:
  SMLoc consumeToken() {
    MCAsmParser &Parser = getParser();
    SMLoc Result = Parser.getTok().getLoc();
    Parser.Lex();
    return Result;
  }

  bool tokenIsStartOfStatement(AsmToken::TokenKind Token) override {
    return Token == AsmToken::LCurly;
  }

  X86TargetStreamer &getTargetStreamer() {
    assert(getParser().getStreamer().getTargetStreamer() &&
           "do not have a target streamer");
    MCTargetStreamer &TS = *getParser().getStreamer().getTargetStreamer();
    return static_cast<X86TargetStreamer &>(TS);
  }

  unsigned MatchInstruction(const OperandVector &Operands, MCInst &Inst,
                            uint64_t &ErrorInfo, FeatureBitset &MissingFeatures,
                            bool matchingInlineAsm, unsigned VariantID = 0) {
    // In Code16GCC mode, match as 32-bit.
    if (Code16GCC)
      SwitchMode(X86::Is32Bit);
    unsigned rv = MatchInstructionImpl(Operands, Inst, ErrorInfo,
                                       MissingFeatures, matchingInlineAsm,
                                       VariantID);
    if (Code16GCC)
      SwitchMode(X86::Is16Bit);
    return rv;
  }

  enum InfixCalculatorTok {
    IC_OR = 0,
    IC_XOR,
    IC_AND,
    IC_LSHIFT,
    IC_RSHIFT,
    IC_PLUS,
    IC_MINUS,
    IC_MULTIPLY,
    IC_DIVIDE,
    IC_MOD,
    IC_NOT,
    IC_NEG,
    IC_RPAREN,
    IC_LPAREN,
    IC_IMM,
    IC_REGISTER
  };

  enum IntelOperatorKind {
    IOK_INVALID = 0,
    IOK_LENGTH,
    IOK_SIZE,
    IOK_TYPE,
  };

  /// An operand of MASM or a part of one: the sum of registers, a symbol and a
  /// constant.
  struct MasmOperand {
    MasmConstant Value;
    const MCExpr *Sym = nullptr;
    StringRef SymName;
    MCRegister BaseReg, IndexReg;
    MCRegister FrameReg; ///< Of a parameter or LOCAL.
    unsigned Scale = 0;  ///< Of IndexReg if it was written.
    /// Sym has a value that does not depend on the address of its section: it
    /// is the difference of labels.
    bool IsAbsolute = false;
    bool IsAddress = false; ///< Sym is a label, not its OFFSET.
    bool IsOffset = false;  ///< Sym is the OFFSET of a label.
    bool HasBrackets = false;
    AsmTypeInfo Type;
    AsmTypeInfo FieldType; ///< For TYPE struct.field, which is a constant.
    bool HasField = false; ///< A field of a structure was added.

    bool hasRegister() const { return BaseReg || IndexReg || FrameReg; }
    /// An address, which only + and - can be applied to.
    bool isRelocatable() const { return Sym && !IsAbsolute; }
    const MCExpr *getExpr(MCContext &Ctx) const {
      const MCExpr *Constant = Value.createExpr(Ctx);
      if (!Sym)
        return Constant;
      return Value.Magnitude ? MCBinaryExpr::createAdd(Sym, Constant, Ctx)
                             : Sym;
    }
  };
  unsigned MasmBracketDepth = 0;
  unsigned MasmParenDepth = 0;
  bool MasmBareRegister = false;

  class InfixCalculator {
    typedef std::pair< InfixCalculatorTok, int64_t > ICToken;
    SmallVector<InfixCalculatorTok, 4> InfixOperatorStack;
    SmallVector<ICToken, 4> PostfixStack;

    bool isUnaryOperator(InfixCalculatorTok Op) const {
      return Op == IC_NEG || Op == IC_NOT;
    }

  public:
    int64_t popOperand() {
      assert (!PostfixStack.empty() && "Poped an empty stack!");
      ICToken Op = PostfixStack.pop_back_val();
      if (!(Op.first == IC_IMM || Op.first == IC_REGISTER))
        return -1; // The invalid Scale value will be caught later by checkScale
      return Op.second;
    }
    void pushOperand(InfixCalculatorTok Op, int64_t Val = 0) {
      assert ((Op == IC_IMM || Op == IC_REGISTER) &&
              "Unexpected operand!");
      PostfixStack.push_back(std::make_pair(Op, Val));
    }

    void popOperator() { InfixOperatorStack.pop_back(); }
    void pushOperator(InfixCalculatorTok Op) {
      // Push the new operator if the stack is empty.
      if (InfixOperatorStack.empty()) {
        InfixOperatorStack.push_back(Op);
        return;
      }

      // Push the new operator if it has a higher precedence than the operator
      // on the top of the stack or the operator on the top of the stack is a
      // left parentheses.
      unsigned Idx = InfixOperatorStack.size() - 1;
      InfixCalculatorTok StackOp = InfixOperatorStack[Idx];
      if (OpPrecedence[Op] > OpPrecedence[StackOp] || StackOp == IC_LPAREN) {
        InfixOperatorStack.push_back(Op);
        return;
      }

      // The operator on the top of the stack has higher precedence than the
      // new operator.
      unsigned ParenCount = 0;
      while (true) {
        // Nothing to process.
        if (InfixOperatorStack.empty())
          break;

        Idx = InfixOperatorStack.size() - 1;
        StackOp = InfixOperatorStack[Idx];
        if (!(OpPrecedence[StackOp] >= OpPrecedence[Op] || ParenCount))
          break;

        // If we have an even parentheses count and we see a left parentheses,
        // then stop processing.
        if (!ParenCount && StackOp == IC_LPAREN)
          break;

        if (StackOp == IC_RPAREN) {
          ++ParenCount;
          InfixOperatorStack.pop_back();
        } else if (StackOp == IC_LPAREN) {
          --ParenCount;
          InfixOperatorStack.pop_back();
        } else {
          InfixOperatorStack.pop_back();
          PostfixStack.push_back(std::make_pair(StackOp, 0));
        }
      }
      // Push the new operator.
      InfixOperatorStack.push_back(Op);
    }

    /// Calculate the value. An expression without one (a register under an
    /// operator other than + and -, a division by zero) sets \p ErrMsg.
    int64_t execute(StringRef *ErrMsg = nullptr) {
      auto Fail = [&](StringRef Msg) {
        if (ErrMsg && ErrMsg->empty())
          *ErrMsg = Msg;
        return int64_t(0);
      };
      // Push any remaining operators onto the postfix stack.
      while (!InfixOperatorStack.empty()) {
        InfixCalculatorTok StackOp = InfixOperatorStack.pop_back_val();
        if (StackOp != IC_LPAREN && StackOp != IC_RPAREN)
          PostfixStack.push_back(std::make_pair(StackOp, 0));
      }

      if (PostfixStack.empty())
        return 0;

      SmallVector<ICToken, 16> OperandStack;
      for (const ICToken &Op : PostfixStack) {
        if (Op.first == IC_IMM || Op.first == IC_REGISTER) {
          OperandStack.push_back(Op);
        } else if (isUnaryOperator(Op.first)) {
          if (OperandStack.empty())
            return Fail("expected an operand in expression");
          ICToken Operand = OperandStack.pop_back_val();
          if (Operand.first != IC_IMM)
            Fail("register in a constant expression");
          switch (Op.first) {
          default:
            report_fatal_error("Unexpected operator!");
            break;
          case IC_NEG:
            OperandStack.push_back(std::make_pair(IC_IMM, -Operand.second));
            break;
          case IC_NOT:
            OperandStack.push_back(std::make_pair(IC_IMM, ~Operand.second));
            break;
          }
        } else {
          if (OperandStack.size() < 2)
            return Fail("expected an operand in expression");
          int64_t Val;
          ICToken Op2 = OperandStack.pop_back_val();
          ICToken Op1 = OperandStack.pop_back_val();
          if (Op.first != IC_PLUS && Op.first != IC_MINUS &&
              (Op1.first != IC_IMM || Op2.first != IC_IMM))
            Fail("register in a constant expression");
          switch (Op.first) {
          default:
            report_fatal_error("Unexpected operator!");
            break;
          case IC_PLUS:
            Val = Op1.second + Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_MINUS:
            Val = Op1.second - Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_MULTIPLY:
            Val = Op1.second * Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_DIVIDE:
            // The quotient by -1 is a negation, which may wrap around.
            Val = Op2.second == 0    ? Fail("division by zero")
                  : Op2.second == -1 ? int64_t(-uint64_t(Op1.second))
                                     : Op1.second / Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_MOD:
            Val = Op2.second == 0    ? Fail("division by zero")
                  : Op2.second == -1 ? 0
                                     : Op1.second % Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_OR:
            Val = Op1.second | Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_XOR:
            Val = Op1.second ^ Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_AND:
            Val = Op1.second & Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_LSHIFT:
            Val = Op1.second << Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          case IC_RSHIFT:
            Val = Op1.second >> Op2.second;
            OperandStack.push_back(std::make_pair(IC_IMM, Val));
            break;
          }
        }
      }
      if (OperandStack.size() != 1)
        return Fail("expected an operator in expression");
      return OperandStack.pop_back_val().second;
    }
  };

  enum IntelExprState {
    IES_INIT,
    IES_OR,
    IES_XOR,
    IES_AND,
    IES_LSHIFT,
    IES_RSHIFT,
    IES_PLUS,
    IES_MINUS,
    IES_OFFSET,
    IES_NOT,
    IES_MULTIPLY,
    IES_DIVIDE,
    IES_MOD,
    IES_LBRAC,
    IES_RBRAC,
    IES_LPAREN,
    IES_RPAREN,
    IES_REGISTER,
    IES_INTEGER,
    IES_ERROR
  };

  class IntelExprStateMachine {
    IntelExprState State = IES_INIT, PrevState = IES_ERROR;
    MCRegister BaseReg, IndexReg, TmpReg;
    MCRegister FrameReg; // Of a MASM parameter or LOCAL.
    unsigned Scale = 0;
    int64_t Imm = 0;
    const MCExpr *Sym = nullptr;
    StringRef SymName;
    InfixCalculator IC;
    InlineAsmIdentifierInfo Info;
    short BracCount = 0;
    bool MemExpr = false;
    bool BracketUsed = false;
    bool NegativeAdditiveTerm = false;
    SMLoc NegativeAdditiveTermLoc;
    bool OffsetOperator = false;
    bool AttachToOperandIdx = false;
    bool IsPIC = false;
    SMLoc OffsetOperatorLoc;
    AsmTypeInfo CurType;
    unsigned MasmImmSize = 0;
    /// See X86Operand::ImmOp.
    uint8_t MasmType = 0;
    bool MasmWeak = false;
    bool MasmTrunc = false;
    bool MasmWide = false;
    bool MasmOverflow32 = false;
    bool MasmNot = false;
    bool MasmDistance = false;
    bool MasmNeg = false;
    bool MasmField = false;
    bool MasmFieldBracketed = false; ///< The field follows brackets.

    bool setSymRef(const MCExpr *Val, StringRef ID, StringRef &ErrMsg) {
      if (Sym) {
        ErrMsg = "cannot use more than one symbol in memory operand";
        return true;
      }
      Sym = Val;
      SymName = ID;
      return false;
    }

  public:
    IntelExprStateMachine() = default;

    void addImm(int64_t imm) { Imm += imm; }
    /// Take the result of parseMasmExpression().
    void setMasmOperand(const MasmOperand &Operand) {
      State = IES_INTEGER;
      MasmConstant Value = Operand.Value;
      // ML.EXE: a weak type is gone when the low 32 bits fit in a signed byte;
      // the value is then taken modulo 2^32 (100000005h + LOW 0 is 5).
      MasmTrunc = Value.losesWeakType();
      if (MasmTrunc) {
        Value.SizeInBytes = 0;
        Value.Weak = false;
      }
      Imm = Value.getValue();
      MasmType = Operand.Sym ? 0 : Value.getType();
      MasmWeak = MasmType && Value.Weak;
      MasmWide = !Operand.Sym && Value.SizeInBytes != MasmConstant::Distance &&
                 !Value.isSigned32BitImm();
      MasmOverflow32 = false;
      MasmNot = !Operand.Sym && Value.SizeInBytes == MasmConstant::Not;
      MasmDistance = Operand.Value.SizeInBytes == MasmConstant::Distance;
      MasmNeg = Operand.Value.Negative;
      MasmField = Operand.HasField && !Operand.Sym && !Operand.hasRegister();
      MasmFieldBracketed = MasmField && Operand.HasBrackets;
      MasmImmSize = Operand.Sym ? MasmConstant::Distance : Value.SizeInBytes % 8;
      if (!MasmImmSize && MasmWide)
        MasmImmSize = 8;
      Sym = Operand.Sym;
      SymName = Operand.SymName;
      BaseReg = Operand.BaseReg;
      IndexReg = Operand.IndexReg;
      FrameReg = Operand.FrameReg;
      Scale = Operand.Scale;
      MemExpr =
          Operand.HasBrackets || Operand.IsAddress || Operand.hasRegister();
      BracketUsed = Operand.HasBrackets;
      OffsetOperator = Operand.IsOffset;
      CurType = Operand.Type;
    }
    /// See X86Operand::ImmOp.
    unsigned getMasmImmSize() const { return MasmImmSize; }
    uint8_t getMasmType() const { return MasmType; }
    bool isMasmWeak() const { return MasmWeak; }
    bool isMasmTrunc() const { return MasmTrunc; }
    bool isMasmWide() const { return MasmWide; }
    bool isMasmOverflow32() const { return MasmOverflow32; }
    bool isMasmNot() const { return MasmNot; }
    bool isMasmDistance() const { return MasmDistance; }
    bool isMasmNeg() const { return MasmNeg; }
    bool isMasmField() const { return MasmField; }
    bool isMasmFieldBracketed() const { return MasmFieldBracketed; }
    /// The 32-bit ML.EXE: a constant that does not fit in 32 bits, which PUSH
    /// (\p PushOnly) or NOT takes modulo 2^32, as an immediate of 32 bits.
    void setMasmOverflow(bool PushOnly) {
      MasmImmSize = MasmConstant::Distance;
      MasmOverflow32 = PushOnly;
      // (NOT: ML.EXE takes it in a word or more, not in a byte.)
      if (!PushOnly)
        MasmType = 2;
    }
    short getBracCount() const { return BracCount; }
    bool isMemExpr() const { return MemExpr; }
    bool isBracketUsed() const { return BracketUsed; }
    bool isOffsetOperator() const { return OffsetOperator; }
    SMLoc getOffsetLoc() const { return OffsetOperatorLoc; }
    MCRegister getBaseReg() const { return BaseReg; }
    MCRegister getIndexReg() const { return IndexReg; }
    MCRegister getFrameReg() const { return FrameReg; }
    unsigned getScale() const { return Scale; }
    const MCExpr *getSym() const { return Sym; }
    StringRef getSymName() const { return SymName; }
    StringRef getType() const { return CurType.Name; }
    unsigned getSize() const { return CurType.Size; }
    unsigned getElementSize() const { return CurType.ElementSize; }
    unsigned getLength() const { return CurType.Length; }
    int64_t getImm() { return Imm + IC.execute(); }
    /// Whether the expression has no value; \p ErrMsg says why.
    bool checkValue(StringRef &ErrMsg) {
      IC.execute(&ErrMsg);
      return !ErrMsg.empty();
    }
    bool isValidEndState() const {
      return State == IES_RBRAC || State == IES_RPAREN ||
             State == IES_INTEGER || State == IES_REGISTER ||
             State == IES_OFFSET;
    }

    // Is the intel expression appended after an operand index.
    // [OperandIdx][Intel Expression]
    // This is neccessary for checking if it is an independent
    // intel expression at back end when parse inline asm.
    void setAppendAfterOperand() { AttachToOperandIdx = true; }

    bool isPIC() const { return IsPIC; }
    void setPIC() { IsPIC = true; }

    bool hadError() const { return State == IES_ERROR; }
    SMLoc getErrorLoc(SMLoc DefaultLoc) const {
      return NegativeAdditiveTerm ? NegativeAdditiveTermLoc : DefaultLoc;
    }
    const InlineAsmIdentifierInfo &getIdentifierInfo() const { return Info; }

    bool regsUseUpError(StringRef &ErrMsg) {
      // This case mostly happen in inline asm, e.g. Arr[BaseReg + IndexReg]
      // can not intruduce additional register in inline asm in PIC model.
      if (IsPIC && AttachToOperandIdx)
        ErrMsg = "Don't use 2 or more regs for mem offset in PIC model!";
      else
        ErrMsg = "BaseReg/IndexReg already set!";
      return true;
    }

    void onOr() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
        State = IES_OR;
        IC.pushOperator(IC_OR);
        break;
      }
      PrevState = CurrState;
    }
    void onXor() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
        State = IES_XOR;
        IC.pushOperator(IC_XOR);
        break;
      }
      PrevState = CurrState;
    }
    void onAnd() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
        State = IES_AND;
        IC.pushOperator(IC_AND);
        break;
      }
      PrevState = CurrState;
    }
    void onLShift() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
        State = IES_LSHIFT;
        IC.pushOperator(IC_LSHIFT);
        break;
      }
      PrevState = CurrState;
    }
    void onRShift() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
        State = IES_RSHIFT;
        IC.pushOperator(IC_RSHIFT);
        break;
      }
      PrevState = CurrState;
    }
    bool onPlus(StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
      case IES_REGISTER:
      case IES_OFFSET:
        State = IES_PLUS;
        IC.pushOperator(IC_PLUS);
        NegativeAdditiveTerm = false;
        NegativeAdditiveTermLoc = SMLoc();
        if (CurrState == IES_REGISTER && PrevState != IES_MULTIPLY) {
          // If we already have a BaseReg, then assume this is the IndexReg with
          // no explicit scale.
          if (!BaseReg) {
            BaseReg = TmpReg;
          } else {
            if (IndexReg)
              return regsUseUpError(ErrMsg);
            IndexReg = TmpReg;
            Scale = 0;
          }
        }
        break;
      }
      PrevState = CurrState;
      return false;
    }
    bool onMinus(SMLoc MinusLoc, StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_OR:
      case IES_XOR:
      case IES_AND:
      case IES_LSHIFT:
      case IES_RSHIFT:
      case IES_PLUS:
      case IES_NOT:
      case IES_MULTIPLY:
      case IES_DIVIDE:
      case IES_MOD:
      case IES_LPAREN:
      case IES_RPAREN:
      case IES_LBRAC:
      case IES_RBRAC:
      case IES_INTEGER:
      case IES_REGISTER:
      case IES_INIT:
      case IES_OFFSET:
        State = IES_MINUS;
        // push minus operator if it is not a negate operator
        if (CurrState == IES_REGISTER || CurrState == IES_RPAREN ||
            CurrState == IES_INTEGER || CurrState == IES_RBRAC ||
            CurrState == IES_OFFSET) {
          IC.pushOperator(IC_MINUS);
          NegativeAdditiveTerm = true;
          NegativeAdditiveTermLoc = MinusLoc;
        } else if (PrevState == IES_REGISTER && CurrState == IES_MULTIPLY) {
          // We have negate operator for Scale: it's illegal
          ErrMsg = "Scale can't be negative";
          return true;
        } else
          IC.pushOperator(IC_NEG);
        if (CurrState == IES_REGISTER && PrevState != IES_MULTIPLY) {
          // If we already have a BaseReg, then assume this is the IndexReg with
          // no explicit scale.
          if (!BaseReg) {
            BaseReg = TmpReg;
          } else {
            if (IndexReg)
              return regsUseUpError(ErrMsg);
            IndexReg = TmpReg;
            Scale = 0;
          }
        }
        break;
      }
      PrevState = CurrState;
      return false;
    }
    void onNot() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_OR:
      case IES_XOR:
      case IES_AND:
      case IES_LSHIFT:
      case IES_RSHIFT:
      case IES_PLUS:
      case IES_MINUS:
      case IES_NOT:
      case IES_MULTIPLY:
      case IES_DIVIDE:
      case IES_MOD:
      case IES_LPAREN:
      case IES_LBRAC:
      case IES_INIT:
        State = IES_NOT;
        IC.pushOperator(IC_NOT);
        break;
      }
      PrevState = CurrState;
    }
    bool onRegister(MCRegister Reg, StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_PLUS:
      case IES_MINUS:
      case IES_LPAREN:
      case IES_LBRAC:
        State = IES_REGISTER;
        TmpReg = Reg;
        IC.pushOperand(IC_REGISTER);
        break;
      case IES_MULTIPLY:
        // Index Register - Scale * Register
        if (PrevState == IES_INTEGER) {
          if (IndexReg)
            return regsUseUpError(ErrMsg);
          if (NegativeAdditiveTerm) {
            ErrMsg = "Scale can't be negative";
            return true;
          }
          State = IES_REGISTER;
          IndexReg = Reg;
          // Get the scale and replace the 'Scale * Register' with '0'.
          Scale = IC.popOperand();
          if (checkScale(Scale, ErrMsg))
            return true;
          IC.pushOperand(IC_IMM);
          IC.popOperator();
        } else {
          State = IES_ERROR;
        }
        break;
      }
      PrevState = CurrState;
      return false;
    }
    bool onIdentifierExpr(const MCExpr *SymRef, StringRef SymRefName,
                          const InlineAsmIdentifierInfo &IDInfo,
                          const AsmTypeInfo &Type, bool ParsingMSInlineAsm,
                          StringRef &ErrMsg) {
      // InlineAsm: Treat an enum value as an integer
      if (ParsingMSInlineAsm)
        if (IDInfo.isKind(InlineAsmIdentifierInfo::IK_EnumVal))
          return onInteger(IDInfo.Enum.EnumVal, ErrMsg);
      // Treat a symbolic constant like an integer
      if (auto *CE = dyn_cast<MCConstantExpr>(SymRef))
        return onInteger(CE->getValue(), ErrMsg);
      PrevState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_PLUS:
      case IES_MINUS:
      case IES_NOT:
      case IES_INIT:
      case IES_LBRAC:
      case IES_LPAREN:
        if (setSymRef(SymRef, SymRefName, ErrMsg))
          return true;
        MemExpr = true;
        State = IES_INTEGER;
        IC.pushOperand(IC_IMM);
        if (ParsingMSInlineAsm)
          Info = IDInfo;
        setTypeInfo(Type);
        break;
      }
      return false;
    }
    bool onInteger(int64_t TmpInt, StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_PLUS:
      case IES_MINUS:
      case IES_NOT:
      case IES_OR:
      case IES_XOR:
      case IES_AND:
      case IES_LSHIFT:
      case IES_RSHIFT:
      case IES_DIVIDE:
      case IES_MOD:
      case IES_MULTIPLY:
      case IES_LPAREN:
      case IES_INIT:
      case IES_LBRAC:
        State = IES_INTEGER;
        if (PrevState == IES_REGISTER && CurrState == IES_MULTIPLY) {
          // Index Register - Register * Scale
          if (IndexReg)
            return regsUseUpError(ErrMsg);
          if (NegativeAdditiveTerm) {
            ErrMsg = "Scale can't be negative";
            return true;
          }
          IndexReg = TmpReg;
          Scale = TmpInt;
          if (checkScale(Scale, ErrMsg))
            return true;
          // Get the scale and replace the 'Register * Scale' with '0'.
          IC.popOperator();
        } else {
          IC.pushOperand(IC_IMM, TmpInt);
        }
        break;
      }
      PrevState = CurrState;
      return false;
    }
    void onStar() {
      PrevState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_REGISTER:
      case IES_RPAREN:
        State = IES_MULTIPLY;
        IC.pushOperator(IC_MULTIPLY);
        break;
      }
    }
    void onDivide() {
      PrevState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
        State = IES_DIVIDE;
        IC.pushOperator(IC_DIVIDE);
        break;
      }
    }
    void onMod() {
      PrevState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_RPAREN:
        State = IES_MOD;
        IC.pushOperator(IC_MOD);
        break;
      }
    }
    bool onLBrac() {
      if (BracCount)
        return true;
      PrevState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_RBRAC:
      case IES_INTEGER:
      case IES_RPAREN:
        State = IES_PLUS;
        IC.pushOperator(IC_PLUS);
        CurType.Length = 1;
        CurType.Size = CurType.ElementSize;
        break;
      case IES_INIT:
        assert(!BracCount && "BracCount should be zero on parsing's start");
        State = IES_LBRAC;
        break;
      }
      MemExpr = true;
      BracketUsed = true;
      BracCount++;
      return false;
    }
    bool onRBrac(StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_OFFSET:
      case IES_REGISTER:
      case IES_RPAREN:
        if (BracCount-- != 1) {
          ErrMsg = "unexpected bracket encountered";
          return true;
        }
        State = IES_RBRAC;
        if (CurrState == IES_REGISTER && PrevState != IES_MULTIPLY) {
          // If we already have a BaseReg, then assume this is the IndexReg with
          // no explicit scale.
          if (!BaseReg) {
            BaseReg = TmpReg;
          } else {
            if (IndexReg)
              return regsUseUpError(ErrMsg);
            if (NegativeAdditiveTerm) {
              ErrMsg = "Scale can't be negative";
              return true;
            }
            IndexReg = TmpReg;
            Scale = 0;
          }
        }
        NegativeAdditiveTerm = false;
        NegativeAdditiveTermLoc = SMLoc();
        break;
      }
      PrevState = CurrState;
      return false;
    }
    void onLParen() {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_PLUS:
      case IES_MINUS:
      case IES_NOT:
      case IES_OR:
      case IES_XOR:
      case IES_AND:
      case IES_LSHIFT:
      case IES_RSHIFT:
      case IES_MULTIPLY:
      case IES_DIVIDE:
      case IES_MOD:
      case IES_LPAREN:
      case IES_INIT:
      case IES_LBRAC:
        State = IES_LPAREN;
        IC.pushOperator(IC_LPAREN);
        break;
      }
      PrevState = CurrState;
    }
    bool onRParen(StringRef &ErrMsg) {
      IntelExprState CurrState = State;
      switch (State) {
      default:
        State = IES_ERROR;
        break;
      case IES_INTEGER:
      case IES_OFFSET:
      case IES_REGISTER:
      case IES_RBRAC:
      case IES_RPAREN:
        State = IES_RPAREN;
        // In the case of a multiply, onRegister has already set IndexReg
        // directly, with appropriate scale.
        // Otherwise if we just saw a register it has only been stored in
        // TmpReg, so we need to store it into the state machine.
        if (CurrState == IES_REGISTER && PrevState != IES_MULTIPLY) {
          // If we already have a BaseReg, then assume this is the IndexReg with
          // no explicit scale.
          if (!BaseReg) {
            BaseReg = TmpReg;
          } else {
            if (IndexReg)
              return regsUseUpError(ErrMsg);
            if (NegativeAdditiveTerm) {
              ErrMsg = "Scale can't be negative";
              return true;
            }
            IndexReg = TmpReg;
            Scale = 0;
          }
        }
        IC.pushOperator(IC_RPAREN);
        break;
      }
      PrevState = CurrState;
      return false;
    }
    bool onOffset(const MCExpr *Val, SMLoc OffsetLoc, StringRef ID,
                  const InlineAsmIdentifierInfo &IDInfo,
                  bool ParsingMSInlineAsm, StringRef &ErrMsg) {
      PrevState = State;
      switch (State) {
      default:
        ErrMsg = "unexpected offset operator expression";
        return true;
      case IES_PLUS:
      case IES_INIT:
      case IES_LBRAC:
        if (setSymRef(Val, ID, ErrMsg))
          return true;
        OffsetOperator = true;
        OffsetOperatorLoc = OffsetLoc;
        State = IES_OFFSET;
        // As we cannot yet resolve the actual value (offset), we retain
        // the requested semantics by pushing a '0' to the operands stack
        IC.pushOperand(IC_IMM);
        if (ParsingMSInlineAsm) {
          Info = IDInfo;
        }
        break;
      }
      return false;
    }
    void setTypeInfo(AsmTypeInfo Type) { CurType = Type; }
  };

  bool Error(SMLoc L, const Twine &Msg, SMRange Range = {},
             bool MatchingInlineAsm = false) {
    MCAsmParser &Parser = getParser();
    if (MatchingInlineAsm) {
      return false;
    }
    return Parser.Error(L, Msg, Range);
  }

  bool MatchRegisterByName(MCRegister &RegNo, StringRef RegName, SMLoc StartLoc,
                           SMLoc EndLoc);
  bool ParseRegister(MCRegister &RegNo, SMLoc &StartLoc, SMLoc &EndLoc,
                     bool RestoreOnFailure);

  std::unique_ptr<X86Operand> DefaultMemSIOperand(SMLoc Loc);
  std::unique_ptr<X86Operand> DefaultMemDIOperand(SMLoc Loc);
  bool IsSIReg(MCRegister Reg);
  MCRegister GetSIDIForRegClass(unsigned RegClassID, bool IsSIReg);
  void
  AddDefaultSrcDestOperands(OperandVector &Operands,
                            std::unique_ptr<llvm::MCParsedAsmOperand> &&Src,
                            std::unique_ptr<llvm::MCParsedAsmOperand> &&Dst);
  bool VerifyAndAdjustOperands(OperandVector &OrigOperands,
                               OperandVector &FinalOperands);
  bool parseOperand(OperandVector &Operands, StringRef Name);
  bool parseATTOperand(OperandVector &Operands);
  bool parseIntelOperand(OperandVector &Operands, StringRef Name);
  bool ParseIntelOffsetOperator(const MCExpr *&Val, StringRef &ID,
                                InlineAsmIdentifierInfo &Info, SMLoc &End);
  bool ParseIntelDotOperator(IntelExprStateMachine &SM, SMLoc &End);
  unsigned IdentifyIntelInlineAsmOperator(StringRef Name);
  unsigned ParseIntelInlineAsmOperator(unsigned OpKind);
  bool combineMasmOperands(MasmOperator Op, MasmOperand &LHS,
                           const MasmOperand &RHS, StringRef &ErrMsg);
  bool parseMasmExpression(IntelExprStateMachine &SM, SMLoc &End);
  bool parseMasmOperators(unsigned Precedence, MasmOperand &Res, SMLoc &End);
  bool parseMasmPrefix(MasmOperand &Res, SMLoc &End);
  bool parseMasmTerm(MasmOperand &Res, SMLoc &End);
  bool parseMasmPrimary(MasmOperand &Res, SMLoc &End);
  bool parseMasmBrackets(MasmOperand &Res, SMLoc &End);
  bool parseMasmParens(MasmOperand &Res, SMLoc &End);
  bool parseMasmField(MasmOperand &Res, SMLoc &End);
  bool ParseRoundingModeOp(SMLoc Start, OperandVector &Operands);
  bool parseCFlagsOp(OperandVector &Operands);
  bool ParseIntelNamedOperator(StringRef Name, IntelExprStateMachine &SM,
                               bool &ParseError, SMLoc &End);
  void RewriteIntelExpression(IntelExprStateMachine &SM, SMLoc Start,
                              SMLoc End);
  bool ParseIntelExpression(IntelExprStateMachine &SM, SMLoc &End);
  bool ParseIntelInlineAsmIdentifier(const MCExpr *&Val, StringRef &Identifier,
                                     InlineAsmIdentifierInfo &Info,
                                     bool IsUnevaluatedOperand, SMLoc &End,
                                     bool IsParsingOffsetOperator = false);
  void tryParseOperandIdx(AsmToken::TokenKind PrevTK,
                          IntelExprStateMachine &SM);

  bool CheckDispOverflow(MCRegister BaseReg, MCRegister IndexReg,
                         const MCExpr *Disp, SMLoc Loc);

  bool ParseMemOperand(MCRegister SegReg, const MCExpr *Disp, SMLoc StartLoc,
                       SMLoc EndLoc, OperandVector &Operands);

  X86::CondCode ParseConditionCode(StringRef CCode);

  bool ParseIntelMemoryOperandSize(unsigned &Size, StringRef *SizeStr);
  bool CreateMemForMSInlineAsm(MCRegister SegReg, const MCExpr *Disp,
                               MCRegister BaseReg, MCRegister IndexReg,
                               unsigned Scale, bool NonAbsMem, SMLoc Start,
                               SMLoc End, unsigned Size, StringRef Identifier,
                               const InlineAsmIdentifierInfo &Info,
                               OperandVector &Operands);

  bool parseDirectiveArch();
  bool parseDirectiveNops(SMLoc L);
  bool parseDirectiveEven(SMLoc L);
  bool ParseDirectiveCode(StringRef IDVal, SMLoc L);

  /// CodeView FPO data directives.
  bool parseDirectiveFPOProc(SMLoc L);
  bool parseDirectiveFPOSetFrame(SMLoc L);
  bool parseDirectiveFPOPushReg(SMLoc L);
  bool parseDirectiveFPOStackAlloc(SMLoc L);
  bool parseDirectiveFPOStackAlign(SMLoc L);
  bool parseDirectiveFPOEndPrologue(SMLoc L);
  bool parseDirectiveFPOEndProc(SMLoc L);

  /// SEH directives.
  bool parseSEHRegisterNumber(unsigned RegClassID, MCRegister &RegNo);
  bool parseDirectiveSEHPushReg(SMLoc);
  bool parseDirectiveSEHPush2Regs(SMLoc, bool SwapRegs = false);
  bool parseDirectiveSEHSetFrame(SMLoc);
  bool parseDirectiveSEHSaveReg(SMLoc);
  bool parseDirectiveSEHSaveXMM(SMLoc);
  bool parseDirectiveSEHPushFrame(SMLoc);

  bool ensureMasmEpilogContext(SMLoc Loc);
  bool ensureMasmPrologContext(SMLoc Loc);

  unsigned checkTargetMatchPredicate(MCInst &Inst) override;

  bool validateInstruction(MCInst &Inst, const OperandVector &Ops);
  bool validateMasmImmediate(const MCInst &Inst, const OperandVector &Ops);
  bool processInstruction(MCInst &Inst, const OperandVector &Ops);
  bool applyForcedOpcodeForm(MCInst &Inst);

  // Load Value Injection (LVI) Mitigations for machine code
  void emitWarningForSpecialLVIInstruction(SMLoc Loc);
  void applyLVICFIMitigation(MCInst &Inst, MCStreamer &Out);
  void applyLVILoadHardeningMitigation(MCInst &Inst, MCStreamer &Out);

  /// Wrapper around MCStreamer::emitInstruction(). Possibly adds
  /// instrumentation around Inst.
  void emitInstruction(MCInst &Inst, OperandVector &Operands, MCStreamer &Out);

  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;

  void MatchFPUWaitAlias(SMLoc IDLoc, X86Operand &Op, OperandVector &Operands,
                         MCStreamer &Out, bool MatchingInlineAsm);

  bool ErrorMissingFeature(SMLoc IDLoc, const FeatureBitset &MissingFeatures,
                           bool MatchingInlineAsm);

  bool matchAndEmitATTInstruction(SMLoc IDLoc, unsigned &Opcode, MCInst &Inst,
                                  OperandVector &Operands, MCStreamer &Out,
                                  uint64_t &ErrorInfo, bool MatchingInlineAsm);

  bool matchAndEmitIntelInstruction(SMLoc IDLoc, unsigned &Opcode, MCInst &Inst,
                                    OperandVector &Operands, MCStreamer &Out,
                                    uint64_t &ErrorInfo,
                                    bool MatchingInlineAsm);

  bool omitRegisterFromClobberLists(MCRegister Reg) override;

  /// Parses AVX512 specific operand primitives: masked registers ({%k<NUM>}, {z})
  /// and memory broadcasting ({1to<NUM>}) primitives, updating Operands vector if required.
  /// return false if no parsing errors occurred, true otherwise.
  bool HandleAVX512Operand(OperandVector &Operands);

  /// ML.EXE's checks of the operands that the tables do not make; true after an
  /// error.
  bool checkMasmOperands(SMLoc IDLoc, OperandVector &Operands);
  /// Make 'type BCST memory' an operand of the tables: {1toN}.
  bool addMasmBroadcast(OperandVector &Operands);
  /// ML.EXE's message for an instruction that has no form with these operands.
  std::string getMasmOperandError(const OperandVector &Operands);
  bool takesMoreMasmOperands();
  /// A binary operator of MASM without its right operand.
  bool checkMasmRightOperand();
  bool isMasmRegisterToken(const AsmToken &Tok);

  bool ParseZ(std::unique_ptr<X86Operand> &Z, SMLoc StartLoc);

  bool is64BitMode() const {
    // FIXME: Can tablegen auto-generate this?
    return getSTI().hasFeature(X86::Is64Bit);
  }
  bool is32BitMode() const {
    // FIXME: Can tablegen auto-generate this?
    return getSTI().hasFeature(X86::Is32Bit);
  }
  bool is16BitMode() const {
    // FIXME: Can tablegen auto-generate this?
    return getSTI().hasFeature(X86::Is16Bit);
  }
  void SwitchMode(unsigned mode) {
    MCSubtargetInfo &STI = copySTI();
    FeatureBitset AllModes({X86::Is64Bit, X86::Is32Bit, X86::Is16Bit});
    FeatureBitset OldMode = STI.getFeatureBits() & AllModes;
    FeatureBitset FB = ComputeAvailableFeatures(
      STI.ToggleFeature(OldMode.flip(mode)));
    setAvailableFeatures(FB);

    assert(FeatureBitset({mode}) == (STI.getFeatureBits() & AllModes));
  }

  unsigned getPointerWidth() {
    if (is16BitMode()) return 16;
    if (is32BitMode()) return 32;
    if (is64BitMode()) return 64;
    llvm_unreachable("invalid mode");
  }

  bool isParsingIntelSyntax() {
    return getParser().getAssemblerDialect();
  }

  /// @name Auto-generated Matcher Functions
  /// {

#define GET_ASSEMBLER_HEADER
#include "X86GenAsmMatcher.inc"

  /// }

public:
  enum X86MatchResultTy {
    Match_Unsupported = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "X86GenAsmMatcher.inc"
  };

  X86AsmParser(const MCSubtargetInfo &sti, MCAsmParser &Parser,
               const MCInstrInfo &mii)
      : MCTargetAsmParser(sti, mii), InstInfo(nullptr), Code16GCC(false) {

    Parser.addAliasForDirective(".word", ".2byte");

    // Initialize the set of available features.
    setAvailableFeatures(ComputeAvailableFeatures(getSTI().getFeatureBits()));
  }

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;

  bool parsePrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc) override;

  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;

  bool ParseDirective(AsmToken DirectiveID) override;
};
} // end anonymous namespace

#define GET_REGISTER_MATCHER
#define GET_SUBTARGET_FEATURE_NAME
#include "X86GenAsmMatcher.inc"

static bool X86CheckMnemonic(StringRef Mnemonic,
                             const FeatureBitset &AvailableFeatures,
                             unsigned VariantID);

/// ML.EXE: the names of CMPPS and the others with a predicate. It does not know
/// those that only spell out the default (EQ_OQ is EQ).
static bool isMasmCompareName(StringRef Name) {
  const bool IsVex = Name.consume_front("v");
  if (!Name.consume_front("cmp") ||
      !(Name.consume_back("ps") || Name.consume_back("pd") ||
        Name.consume_back("ss") || Name.consume_back("sd")))
    return false;
  return StringSwitch<bool>(Name)
      .Cases({"eq", "lt", "le", "unord"}, true)
      .Cases({"neq", "nlt", "nle", "ord"}, true)
      .Cases({"eq_uq", "nge", "ngt", "false"}, IsVex)
      .Cases({"neq_oq", "ge", "gt", "true"}, IsVex)
      .Cases({"eq_os", "lt_oq", "le_oq", "unord_s"}, IsVex)
      .Cases({"neq_us", "nlt_uq", "nle_uq", "ord_s"}, IsVex)
      .Cases({"eq_us", "nge_uq", "ngt_uq", "false_os"}, IsVex)
      .Cases({"neq_os", "ge_oq", "gt_oq", "true_us"}, IsVex)
      .Default(false);
}

/// ML.EXE: a vector instruction takes memory of the size of its elements for
/// the whole operand (ADDPS XMM0, DWORD PTR [EAX]).
static bool isMasmElementSize(StringRef Name, unsigned Bits) {
  const bool IsVex = Name.consume_front("v");
  if (IsVex && (Name == "pxor" || Name == "pand" || Name == "por" ||
                Name == "pandn"))
    return Bits == 8 || Bits == 16 || Bits == 32 || Bits == 64;
  if (IsVex && (Name.starts_with("fmadd") || Name.starts_with("fnmadd") ||
                Name.starts_with("fmsub") || Name.starts_with("fnmsub")))
    return (Bits == 32 && Name.ends_with("ps")) ||
           (Bits == 64 && Name.ends_with("pd"));
  if (IsVex && Name.starts_with("cvt"))
    return false;
  if (IsVex && Name == "pmaddwd")
    return Bits == 16;
  if ((Name == "pcmpistri" || Name == "pcmpestrm") && Bits == 16)
    return true;
  const unsigned Element =
      StringSwitch<unsigned>(Name)
          .Cases({"paddb", "psubb", "paddsb", "paddusb"}, 8)
          .Cases({"psubsb", "psubusb", "pcmpeqb", "pcmpgtb"}, 8)
          .Cases({"punpcklbw", "punpckhbw", "pminub", "pmaxub"}, 8)
          .Cases({"pminsb", "pmaxsb", "pavgb", "psadbw"}, 8)
          .Cases({"pshufb", "psignb", "pabsb", "palignr"}, 8)
          .Cases({"aesenc", "aesenclast", "aesdec", "aesdeclast"}, 8)
          .Cases({"aesimc", "aeskeygenassist", "sha256msg1"}, 8)
          .Cases({"pcmpistri", "pcmpestrm"}, 8)
          .Cases({"paddw", "psubw", "paddsw", "paddusw"}, 16)
          .Cases({"psubsw", "psubusw", "pmullw", "pmulhw"}, 16)
          .Cases({"pmulhuw", "pcmpeqw", "pcmpgtw", "punpcklwd"}, 16)
          .Cases({"punpckhwd", "packsswb", "packuswb", "pminsw"}, 16)
          .Cases({"pmaxsw", "pminuw", "pmaxuw", "pavgw"}, 16)
          .Cases({"phaddw", "psignw", "pabsw", "pmaddubsw"}, 16)
          .Cases({"pmulhrsw", "pshuflw", "pshufhw", "pblendw"}, 16)
          .Case("pclmulqdq", 16)
          .Cases({"movaps", "movups", "movntps", "addps"}, 32)
          .Cases({"subps", "mulps", "divps", "minps"}, 32)
          .Cases({"maxps", "sqrtps", "rcpps", "rsqrtps"}, 32)
          .Cases({"andps", "andnps", "orps", "xorps"}, 32)
          .Cases({"unpcklps", "unpckhps", "movsldup", "movshdup"}, 32)
          .Cases({"haddps", "hsubps", "addsubps", "cvtps2dq"}, 32)
          .Cases({"cvttps2dq", "cvtdq2ps", "paddd", "psubd"}, 32)
          .Cases({"pmuludq", "pmaddwd", "pmulld", "pmuldq"}, 32)
          .Cases({"pcmpeqd", "pcmpgtd", "punpckldq", "punpckhdq"}, 32)
          .Cases({"packssdw", "packusdw", "pminsd", "pminud"}, 32)
          .Cases({"pmaxsd", "pmaxud", "phaddd", "psignd"}, 32)
          .Cases({"pabsd", "shufps", "pshufd", "blendps"}, 32)
          .Cases({"roundps", "dpps", "mpsadbw", "cmpps"}, 32)
          .Cases({"psllvd", "permd", "permps", "permilps"}, IsVex ? 32 : 0)
          .Cases({"blendvps", "insertf128", "pxord"}, IsVex ? 32 : 0)
          .Cases({"movapd", "movupd", "addpd", "subpd"}, 64)
          .Cases({"mulpd", "divpd", "minpd", "maxpd"}, 64)
          .Cases({"sqrtpd", "andpd", "andnpd", "orpd"}, 64)
          .Cases({"xorpd", "unpcklpd", "unpckhpd", "haddpd"}, 64)
          .Cases({"hsubpd", "addsubpd", "cvtpd2ps", "cvtpd2dq"}, 64)
          .Cases({"cvttpd2dq", "paddq", "psubq", "pcmpeqq"}, 64)
          .Cases({"pcmpgtq", "punpcklqdq", "punpckhqdq"}, 64)
          .Cases({"pslld", "psllw", "psllq"}, 64)
          .Cases({"psrld", "psrlq", "psrad"}, 64)
          .Cases({"shufpd", "blendpd", "roundpd", "dppd"}, 64)
          .Cases({"cmppd", "permq"}, 64)
          .Default(0);
  return Element && Bits == Element;
}

/// Without operands (ML.EXE: a syntax error at the first one).
static bool isMasmNoOperandName(StringRef Name) {
  return StringSwitch<bool>(Name)
      .Cases({"cbw", "cwde", "cdqe", "cwd", "cdq", "cqo"}, true)
      .Cases({"clc", "cld", "cli", "cmc", "stc", "std", "sti"}, true)
      .Cases({"cpuid", "hlt", "lahf", "sahf", "leave", "pause"}, true)
      .Cases({"popf", "popfd", "popfq", "popad"}, true)
      .Cases({"pushf", "pushfd", "pushfq", "pushad"}, true)
      .Cases({"rdtsc", "rdpmc", "syscall", "ud2", "wait"}, true)
      .Cases({"iretd", "iretq", "xgetbv", "emms"}, true)
      .Cases({"lfence", "mfence", "sfence"}, true)
      .Cases({"vzeroupper", "vzeroall"}, true)
      .Cases({"fabs", "fchs", "fcompp", "finit", "fld1", "fldz"}, true)
      .Default(false);
}

/// ML.EXE: the instructions that take \p Prefix.
static bool takesMasmPrefix(StringRef Prefix, StringRef Name) {
  if (Prefix == "lock")
    return StringSwitch<bool>(Name)
        .Cases({"add", "adc", "sub", "sbb", "and", "or", "xor"}, true)
        .Cases({"inc", "dec", "neg", "not"}, true)
        .Cases({"bt", "bts", "btr", "btc"}, true)
        .Cases({"xchg", "xadd", "cmpxchg"}, true)
        .Cases({"cmpxchg8b", "cmpxchg16b"}, true)
        .Default(false);
  if (Prefix == "rep")
    return StringSwitch<bool>(Name)
        .Cases({"movs", "movsb", "movsw", "movsd", "movsq"}, true)
        .Cases({"lods", "lodsb", "lodsw", "lodsd", "lodsq"}, true)
        .Cases({"stos", "stosb", "stosw", "stosd", "stosq"}, true)
        .Cases({"ins", "insb", "insw", "insd"}, true)
        .Cases({"outs", "outsb", "outsw", "outsd"}, true)
        .Default(false);
  if (StringSwitch<bool>(Name)
          .Cases({"cmps", "cmpsb", "cmpsw", "cmpsd", "cmpsq"}, true)
          .Cases({"scas", "scasb", "scasw", "scasd", "scasq"}, true)
          .Default(false))
    return true;
  // (REPNE is BND there.)
  return (Prefix == "repne" || Prefix == "repnz") &&
         (Name == "call" || Name == "ret" || Name.starts_with("j"));
}

static bool CheckBaseRegAndIndexRegAndScale(MCRegister BaseReg,
                                            MCRegister IndexReg, unsigned Scale,
                                            bool Is64BitMode,
                                            StringRef &ErrMsg) {
  // If we have both a base register and an index register make sure they are
  // both 64-bit or 32-bit registers.
  // To support VSIB, IndexReg can be 128-bit or 256-bit registers.

  if (BaseReg &&
      !(BaseReg == X86::RIP || BaseReg == X86::EIP ||
        getX86MCRegisterClass(X86::GR16RegClassID).contains(BaseReg) ||
        getX86MCRegisterClass(X86::GR32RegClassID).contains(BaseReg) ||
        getX86MCRegisterClass(X86::GR64RegClassID).contains(BaseReg))) {
    ErrMsg = "invalid base+index expression";
    return true;
  }

  if (IndexReg &&
      !(IndexReg == X86::EIZ || IndexReg == X86::RIZ ||
        getX86MCRegisterClass(X86::GR16RegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::GR32RegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::GR64RegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::VR128XRegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::VR256XRegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::VR512RegClassID).contains(IndexReg))) {
    ErrMsg = "invalid base+index expression";
    return true;
  }

  if (((BaseReg == X86::RIP || BaseReg == X86::EIP) && IndexReg) ||
      IndexReg == X86::EIP || IndexReg == X86::RIP || IndexReg == X86::ESP ||
      IndexReg == X86::RSP) {
    ErrMsg = "invalid base+index expression";
    return true;
  }

  // Check for use of invalid 16-bit registers. Only BX/BP/SI/DI are allowed,
  // and then only in non-64-bit modes.
  if (getX86MCRegisterClass(X86::GR16RegClassID).contains(BaseReg) &&
      (Is64BitMode || (BaseReg != X86::BX && BaseReg != X86::BP &&
                       BaseReg != X86::SI && BaseReg != X86::DI))) {
    ErrMsg = "invalid 16-bit base register";
    return true;
  }

  if (!BaseReg &&
      getX86MCRegisterClass(X86::GR16RegClassID).contains(IndexReg)) {
    ErrMsg = "16-bit memory operand may not include only index register";
    return true;
  }

  if (BaseReg && IndexReg) {
    if (getX86MCRegisterClass(X86::GR64RegClassID).contains(BaseReg) &&
        (getX86MCRegisterClass(X86::GR16RegClassID).contains(IndexReg) ||
         getX86MCRegisterClass(X86::GR32RegClassID).contains(IndexReg) ||
         IndexReg == X86::EIZ)) {
      ErrMsg = "base register is 64-bit, but index register is not";
      return true;
    }
    if (getX86MCRegisterClass(X86::GR32RegClassID).contains(BaseReg) &&
        (getX86MCRegisterClass(X86::GR16RegClassID).contains(IndexReg) ||
         getX86MCRegisterClass(X86::GR64RegClassID).contains(IndexReg) ||
         IndexReg == X86::RIZ)) {
      ErrMsg = "base register is 32-bit, but index register is not";
      return true;
    }
    if (getX86MCRegisterClass(X86::GR16RegClassID).contains(BaseReg)) {
      if (getX86MCRegisterClass(X86::GR32RegClassID).contains(IndexReg) ||
          getX86MCRegisterClass(X86::GR64RegClassID).contains(IndexReg)) {
        ErrMsg = "base register is 16-bit, but index register is not";
        return true;
      }
      if ((BaseReg != X86::BX && BaseReg != X86::BP) ||
          (IndexReg != X86::SI && IndexReg != X86::DI)) {
        ErrMsg = "invalid 16-bit base/index register combination";
        return true;
      }
    }
  }

  // RIP/EIP-relative addressing is only supported in 64-bit mode.
  if (!Is64BitMode && (BaseReg == X86::RIP || BaseReg == X86::EIP)) {
    ErrMsg = "IP-relative addressing requires 64-bit mode";
    return true;
  }

  return checkScale(Scale, ErrMsg);
}

bool X86AsmParser::MatchRegisterByName(MCRegister &RegNo, StringRef RegName,
                                       SMLoc StartLoc, SMLoc EndLoc) {
  // If we encounter a %, ignore it. This code handles registers with and
  // without the prefix, unprefixed registers can occur in cfi directives.
  RegName.consume_front("%");

  RegNo = MatchRegisterName(RegName);

  // If the match failed, try the register name as lowercase.
  if (!RegNo)
    RegNo = MatchRegisterName(RegName.lower());

  // The "flags" and "mxcsr" registers cannot be referenced directly.
  // Treat it as an identifier instead.
  if (isParsingMSInlineAsm() && isParsingIntelSyntax() &&
      (RegNo == X86::EFLAGS || RegNo == X86::MXCSR))
    RegNo = MCRegister();

  if (!is64BitMode()) {
    // FIXME: This should be done using Requires<Not64BitMode> and
    // Requires<In64BitMode> so "eiz" usage in 64-bit instructions can be also
    // checked.
    if (RegNo == X86::RIZ || RegNo == X86::RIP ||
        getX86MCRegisterClass(X86::GR64RegClassID).contains(RegNo) ||
        X86II::isX86_64NonExtLowByteReg(RegNo) ||
        X86II::isX86_64ExtendedReg(RegNo)) {
      return Error(StartLoc,
                   "register %" + RegName + " is only available in 64-bit mode",
                   SMRange(StartLoc, EndLoc));
    }
  }

  if (X86II::isApxExtendedReg(RegNo))
    UseApxExtendedReg = true;

  // If this is "db[0-15]", match it as an alias
  // for dr[0-15]. Not in MASM, which has no such names (db8 DB 0 is a
  // variable; ML64.EXE: cmp db8, 80h = 80 3d + REL32_1 db8).
  if (!RegNo && RegName.starts_with("db") && !getParser().isParsingMasm()) {
    if (RegName.size() == 3) {
      switch (RegName[2]) {
      case '0':
        RegNo = X86::DR0;
        break;
      case '1':
        RegNo = X86::DR1;
        break;
      case '2':
        RegNo = X86::DR2;
        break;
      case '3':
        RegNo = X86::DR3;
        break;
      case '4':
        RegNo = X86::DR4;
        break;
      case '5':
        RegNo = X86::DR5;
        break;
      case '6':
        RegNo = X86::DR6;
        break;
      case '7':
        RegNo = X86::DR7;
        break;
      case '8':
        RegNo = X86::DR8;
        break;
      case '9':
        RegNo = X86::DR9;
        break;
      }
    } else if (RegName.size() == 4 && RegName[2] == '1') {
      switch (RegName[3]) {
      case '0':
        RegNo = X86::DR10;
        break;
      case '1':
        RegNo = X86::DR11;
        break;
      case '2':
        RegNo = X86::DR12;
        break;
      case '3':
        RegNo = X86::DR13;
        break;
      case '4':
        RegNo = X86::DR14;
        break;
      case '5':
        RegNo = X86::DR15;
        break;
      }
    }
  }

  if (!RegNo) {
    if (isParsingIntelSyntax())
      return true;
    return Error(StartLoc, "invalid register name", SMRange(StartLoc, EndLoc));
  }
  return false;
}

bool X86AsmParser::ParseRegister(MCRegister &RegNo, SMLoc &StartLoc,
                                 SMLoc &EndLoc, bool RestoreOnFailure) {
  MCAsmParser &Parser = getParser();
  AsmLexer &Lexer = getLexer();
  RegNo = MCRegister();

  SmallVector<AsmToken, 5> Tokens;
  auto OnFailure = [RestoreOnFailure, &Lexer, &Tokens]() {
    if (RestoreOnFailure) {
      while (!Tokens.empty()) {
        Lexer.UnLex(Tokens.pop_back_val());
      }
    }
  };

  const AsmToken &PercentTok = Parser.getTok();
  StartLoc = PercentTok.getLoc();

  // If we encounter a %, ignore it. This code handles registers with and
  // without the prefix, unprefixed registers can occur in cfi directives.
  if (!isParsingIntelSyntax() && PercentTok.is(AsmToken::Percent)) {
    Tokens.push_back(PercentTok);
    Parser.Lex(); // Eat percent token.
  }

  const AsmToken &Tok = Parser.getTok();
  EndLoc = Tok.getEndLoc();

  if (Tok.isNot(AsmToken::Identifier)) {
    OnFailure();
    if (isParsingIntelSyntax()) return true;
    return Error(StartLoc, "invalid register name",
                 SMRange(StartLoc, EndLoc));
  }

  if (MatchRegisterByName(RegNo, Tok.getString(), StartLoc, EndLoc)) {
    OnFailure();
    return true;
  }

  // Parse "%st" as "%st(0)" and "%st(1)", which is multiple tokens.
  if (RegNo == X86::ST0) {
    Tokens.push_back(Tok);
    Parser.Lex(); // Eat 'st'

    // Check to see if we have '(4)' after %st.
    if (Lexer.isNot(AsmToken::LParen))
      return false;
    // Lex the paren.
    Tokens.push_back(Parser.getTok());
    Parser.Lex();

    const AsmToken &IntTok = Parser.getTok();
    if (IntTok.isNot(AsmToken::Integer)) {
      OnFailure();
      return Error(IntTok.getLoc(), "expected stack index");
    }
    switch (IntTok.getIntVal()) {
    case 0: RegNo = X86::ST0; break;
    case 1: RegNo = X86::ST1; break;
    case 2: RegNo = X86::ST2; break;
    case 3: RegNo = X86::ST3; break;
    case 4: RegNo = X86::ST4; break;
    case 5: RegNo = X86::ST5; break;
    case 6: RegNo = X86::ST6; break;
    case 7: RegNo = X86::ST7; break;
    default:
      OnFailure();
      return Error(IntTok.getLoc(), "invalid stack index");
    }

    // Lex IntTok
    Tokens.push_back(IntTok);
    Parser.Lex();
    if (Lexer.isNot(AsmToken::RParen)) {
      OnFailure();
      return Error(Parser.getTok().getLoc(), "expected ')'");
    }

    EndLoc = Parser.getTok().getEndLoc();
    Parser.Lex(); // Eat ')'
    return false;
  }

  EndLoc = Parser.getTok().getEndLoc();

  if (!RegNo) {
    OnFailure();
    if (isParsingIntelSyntax()) return true;
    return Error(StartLoc, "invalid register name",
                 SMRange(StartLoc, EndLoc));
  }

  Parser.Lex(); // Eat identifier token.
  return false;
}

bool X86AsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                 SMLoc &EndLoc) {
  return ParseRegister(Reg, StartLoc, EndLoc, /*RestoreOnFailure=*/false);
}

ParseStatus X86AsmParser::tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                           SMLoc &EndLoc) {
  bool Result = ParseRegister(Reg, StartLoc, EndLoc, /*RestoreOnFailure=*/true);
  bool PendingErrors = getParser().hasPendingError();
  getParser().clearPendingErrors();
  if (PendingErrors)
    return ParseStatus::Failure;
  if (Result)
    return ParseStatus::NoMatch;
  return ParseStatus::Success;
}

std::unique_ptr<X86Operand> X86AsmParser::DefaultMemSIOperand(SMLoc Loc) {
  bool Parse32 = is32BitMode() || Code16GCC;
  MCRegister Basereg =
      is64BitMode() ? X86::RSI : (Parse32 ? X86::ESI : X86::SI);
  const MCExpr *Disp = MCConstantExpr::create(0, getContext());
  return X86Operand::CreateMem(getPointerWidth(), /*SegReg=*/0, Disp,
                               /*BaseReg=*/Basereg, /*IndexReg=*/0, /*Scale=*/1,
                               Loc, Loc, 0);
}

std::unique_ptr<X86Operand> X86AsmParser::DefaultMemDIOperand(SMLoc Loc) {
  bool Parse32 = is32BitMode() || Code16GCC;
  MCRegister Basereg =
      is64BitMode() ? X86::RDI : (Parse32 ? X86::EDI : X86::DI);
  const MCExpr *Disp = MCConstantExpr::create(0, getContext());
  return X86Operand::CreateMem(getPointerWidth(), /*SegReg=*/0, Disp,
                               /*BaseReg=*/Basereg, /*IndexReg=*/0, /*Scale=*/1,
                               Loc, Loc, 0);
}

bool X86AsmParser::IsSIReg(MCRegister Reg) {
  switch (Reg.id()) {
  default: llvm_unreachable("Only (R|E)SI and (R|E)DI are expected!");
  case X86::RSI:
  case X86::ESI:
  case X86::SI:
    return true;
  case X86::RDI:
  case X86::EDI:
  case X86::DI:
    return false;
  }
}

MCRegister X86AsmParser::GetSIDIForRegClass(unsigned RegClassID, bool IsSIReg) {
  switch (RegClassID) {
  default: llvm_unreachable("Unexpected register class");
  case X86::GR64RegClassID:
    return IsSIReg ? X86::RSI : X86::RDI;
  case X86::GR32RegClassID:
    return IsSIReg ? X86::ESI : X86::EDI;
  case X86::GR16RegClassID:
    return IsSIReg ? X86::SI : X86::DI;
  }
}

void X86AsmParser::AddDefaultSrcDestOperands(
    OperandVector& Operands, std::unique_ptr<llvm::MCParsedAsmOperand> &&Src,
    std::unique_ptr<llvm::MCParsedAsmOperand> &&Dst) {
  if (isParsingIntelSyntax()) {
    Operands.push_back(std::move(Dst));
    Operands.push_back(std::move(Src));
  }
  else {
    Operands.push_back(std::move(Src));
    Operands.push_back(std::move(Dst));
  }
}

bool X86AsmParser::VerifyAndAdjustOperands(OperandVector &OrigOperands,
                                           OperandVector &FinalOperands) {

  if (OrigOperands.size() > 1) {
    // Check if sizes match, OrigOperands also contains the instruction name
    assert(OrigOperands.size() == FinalOperands.size() + 1 &&
           "Operand size mismatch");

    SmallVector<std::pair<SMLoc, std::string>, 2> Warnings;
    // Verify types match
    int RegClassID = -1;
    for (unsigned int i = 0; i < FinalOperands.size(); ++i) {
      X86Operand &OrigOp = static_cast<X86Operand &>(*OrigOperands[i + 1]);
      X86Operand &FinalOp = static_cast<X86Operand &>(*FinalOperands[i]);

      if (FinalOp.isReg() &&
          (!OrigOp.isReg() || FinalOp.getReg() != OrigOp.getReg()))
        // Return false and let a normal complaint about bogus operands happen
        return false;

      if (FinalOp.isMem()) {

        if (!OrigOp.isMem())
          // Return false and let a normal complaint about bogus operands happen
          return false;

        MCRegister OrigReg = OrigOp.Mem.BaseReg;
        MCRegister FinalReg = FinalOp.Mem.BaseReg;

        // If we've already encounterd a register class, make sure all register
        // bases are of the same register class
        if (RegClassID != -1 &&
            !getX86MCRegisterClass(RegClassID).contains(OrigReg)) {
          return Error(OrigOp.getStartLoc(),
                       "mismatching source and destination index registers");
        }

        if (getX86MCRegisterClass(X86::GR64RegClassID).contains(OrigReg))
          RegClassID = X86::GR64RegClassID;
        else if (getX86MCRegisterClass(X86::GR32RegClassID).contains(OrigReg))
          RegClassID = X86::GR32RegClassID;
        else if (getX86MCRegisterClass(X86::GR16RegClassID).contains(OrigReg))
          RegClassID = X86::GR16RegClassID;
        else
          // Unexpected register class type
          // Return false and let a normal complaint about bogus operands happen
          return false;

        bool IsSI = IsSIReg(FinalReg);
        FinalReg = GetSIDIForRegClass(RegClassID, IsSI);

        if (FinalReg != OrigReg) {
          std::string RegName = IsSI ? "ES:(R|E)SI" : "ES:(R|E)DI";
          Warnings.push_back(std::make_pair(
              OrigOp.getStartLoc(),
              "memory operand is only for determining the size, " + RegName +
                  " will be used for the location"));
        }

        FinalOp.Mem.Size = OrigOp.Mem.Size;
        FinalOp.Mem.SegReg = OrigOp.Mem.SegReg;
        FinalOp.Mem.BaseReg = FinalReg;
      }
    }

    // Produce warnings only if all the operands passed the adjustment - prevent
    // legal cases like "movsd (%rax), %xmm0" mistakenly produce warnings
    for (auto &WarningMsg : Warnings) {
      Warning(WarningMsg.first, WarningMsg.second);
    }

    // Remove old operands
    for (unsigned int i = 0; i < FinalOperands.size(); ++i)
      OrigOperands.pop_back();
  }
  // OrigOperands.append(FinalOperands.begin(), FinalOperands.end());
  for (auto &Op : FinalOperands)
    OrigOperands.push_back(std::move(Op));

  return false;
}

bool X86AsmParser::parseOperand(OperandVector &Operands, StringRef Name) {
  if (isParsingIntelSyntax())
    return parseIntelOperand(Operands, Name);

  return parseATTOperand(Operands);
}

bool X86AsmParser::CreateMemForMSInlineAsm(
    MCRegister SegReg, const MCExpr *Disp, MCRegister BaseReg,
    MCRegister IndexReg, unsigned Scale, bool NonAbsMem, SMLoc Start, SMLoc End,
    unsigned Size, StringRef Identifier, const InlineAsmIdentifierInfo &Info,
    OperandVector &Operands) {
  // If we found a decl other than a VarDecl, then assume it is a FuncDecl or
  // some other label reference.
  if (Info.isKind(InlineAsmIdentifierInfo::IK_Label)) {
    // Create an absolute memory reference in order to match against
    // instructions taking a PC relative operand.
    Operands.push_back(X86Operand::CreateMem(getPointerWidth(), Disp, Start,
                                             End, Size, Identifier,
                                             Info.Label.Decl));
    return false;
  }
  // We either have a direct symbol reference, or an offset from a symbol.  The
  // parser always puts the symbol on the LHS, so look there for size
  // calculation purposes.
  unsigned FrontendSize = 0;
  void *Decl = nullptr;
  bool IsGlobalLV = false;
  if (Info.isKind(InlineAsmIdentifierInfo::IK_Var)) {
    // Size is in terms of bits in this context.
    FrontendSize = Info.Var.Type * 8;
    Decl = Info.Var.Decl;
    IsGlobalLV = Info.Var.IsGlobalLV;
  }
  // It is widely common for MS InlineAsm to use a global variable and one/two
  // registers in a mmory expression, and though unaccessible via rip/eip.
  if (IsGlobalLV) {
    if (BaseReg || IndexReg) {
      Operands.push_back(X86Operand::CreateMem(getPointerWidth(), Disp, Start,
                                               End, Size, Identifier, Decl, 0,
                                               BaseReg && IndexReg));
      return false;
    }
    if (NonAbsMem)
      BaseReg = 1; // Make isAbsMem() false
  }
  Operands.push_back(X86Operand::CreateMem(
      getPointerWidth(), SegReg, Disp, BaseReg, IndexReg, Scale, Start, End,
      Size,
      /*DefaultBaseReg=*/X86::RIP, Identifier, Decl, FrontendSize));
  return false;
}

// Some binary bitwise operators have a named synonymous
// Query a candidate string for being such a named operator
// and if so - invoke the appropriate handler
bool X86AsmParser::ParseIntelNamedOperator(StringRef Name,
                                           IntelExprStateMachine &SM,
                                           bool &ParseError, SMLoc &End) {
  // A named operator should be either lower or upper case, but not a mix...
  if (Name != Name.lower() && Name != Name.upper())
    return false;
  if (Name.equals_insensitive("not")) {
    SM.onNot();
  } else if (Name.equals_insensitive("or")) {
    SM.onOr();
  } else if (Name.equals_insensitive("shl")) {
    SM.onLShift();
  } else if (Name.equals_insensitive("shr")) {
    SM.onRShift();
  } else if (Name.equals_insensitive("xor")) {
    SM.onXor();
  } else if (Name.equals_insensitive("and")) {
    SM.onAnd();
  } else if (Name.equals_insensitive("mod")) {
    SM.onMod();
  } else if (Name.equals_insensitive("offset")) {
    SMLoc OffsetLoc = getTok().getLoc();
    const MCExpr *Val = nullptr;
    StringRef ID;
    InlineAsmIdentifierInfo Info;
    ParseError = ParseIntelOffsetOperator(Val, ID, Info, End);
    if (ParseError)
      return true;
    StringRef ErrMsg;
    ParseError =
        SM.onOffset(Val, OffsetLoc, ID, Info, isParsingMSInlineAsm(), ErrMsg);
    if (ParseError)
      return Error(SMLoc::getFromPointer(Name.data()), ErrMsg);
  } else {
    return false;
  }
  if (!Name.equals_insensitive("offset"))
    End = consumeToken();
  return true;
}

uint16_t RegSizeInBits(const MCRegisterInfo &MRI, MCRegister RegNo) {
  if (getX86MCRegisterClass(X86::GR8RegClassID).contains(RegNo))
    return 8;
  if (getX86MCRegisterClass(X86::GR16RegClassID).contains(RegNo))
    return 16;
  if (getX86MCRegisterClass(X86::GR32RegClassID).contains(RegNo))
    return 32;
  if (getX86MCRegisterClass(X86::GR64RegClassID).contains(RegNo))
    return 64;
  // Unknown register size
  return 0;
}

/// The size of a register, a vector included, or of memory; 0 if it has none.
static unsigned getMasmOperandBits(const X86Operand &Op,
                                   const MCRegisterInfo &MRI) {
  if (!Op.isReg())
    return Op.isMem() ? Op.Mem.Size : 0;
  const MCRegister Reg = Op.getReg();
  if (getX86MCRegisterClass(X86::VR64RegClassID).contains(Reg))
    return 64;
  if (getX86MCRegisterClass(X86::VR128XRegClassID).contains(Reg))
    return 128;
  if (getX86MCRegisterClass(X86::VR256XRegClassID).contains(Reg))
    return 256;
  if (getX86MCRegisterClass(X86::VR512RegClassID).contains(Reg))
    return 512;
  return RegSizeInBits(MRI, Reg);
}

static bool isMasmGPR(const X86Operand &Op) {
  if (!Op.isReg())
    return false;
  const MCRegister Reg = Op.getReg();
  return getX86MCRegisterClass(X86::GR8RegClassID).contains(Reg) ||
         getX86MCRegisterClass(X86::GR16RegClassID).contains(Reg) ||
         getX86MCRegisterClass(X86::GR32RegClassID).contains(Reg) ||
         getX86MCRegisterClass(X86::GR64RegClassID).contains(Reg);
}

/// The sum, difference etc. of two operands. \returns true and sets \p ErrMsg
/// if there is none.
bool X86AsmParser::combineMasmOperands(MasmOperator Op, MasmOperand &LHS,
                                       const MasmOperand &RHS,
                                       StringRef &ErrMsg) {
  auto Fail = [&](StringRef Msg) {
    ErrMsg = Msg;
    return true;
  };
  MCContext &Ctx = getContext();
  const bool IsSum = Op == MasmOperator::Add || Op == MasmOperator::Sub;

  if (Op == MasmOperator::Mul && (LHS.hasRegister() || RHS.hasRegister())) {
    // A register and its scale, in this or the other order.
    const bool RegisterFirst = LHS.hasRegister();
    const MasmOperand &Reg = RegisterFirst ? LHS : RHS;
    const MasmOperand &Scale = RegisterFirst ? RHS : LHS;
    if (!Reg.BaseReg || Reg.IndexReg || Reg.FrameReg || Reg.Sym ||
        Reg.Value.Magnitude || Reg.HasBrackets || Scale.hasRegister() ||
        Scale.Sym || Scale.HasBrackets)
      return Fail("register in a constant expression");
    if (Scale.Value.Negative)
      return Fail("Scale can't be negative");
    MasmOperand Res;
    Res.IndexReg = Reg.BaseReg;
    Res.Scale = std::min<uint64_t>(Scale.Value.Magnitude, 0xFF);
    if (checkScale(Res.Scale, ErrMsg))
      return true;
    LHS = Res;
    return false;
  }

  if (!IsSum) {
    if (LHS.hasRegister() || RHS.hasRegister() || LHS.HasBrackets ||
        RHS.HasBrackets)
      return Fail("register in a constant expression");
    // ML.EXE: a constant of EXTERN is not compared.
    if (getMasmPrecedence(Op) == getMasmPrecedence(MasmOperator::Eq))
      for (const MasmOperand *O : {static_cast<const MasmOperand *>(&LHS), &RHS})
        if (O->Sym && !O->SymName.empty() &&
            getParser().isMasmExternalConstant(O->SymName)) {
          ErrMsg = Ctx.allocateString(
              ("A2018:invalid use of external symbol : " + O->SymName).str());
          return true;
        }
    if (LHS.isRelocatable() && RHS.isRelocatable() &&
        getMasmPrecedence(Op) == getMasmPrecedence(MasmOperator::Eq)) {
      // Two labels compare like their difference and 0.
      if (combineMasmOperands(MasmOperator::Sub, LHS, RHS, ErrMsg))
        return true;
      return combineMasmOperands(Op, LHS, MasmOperand(), ErrMsg);
    }
    if (LHS.isRelocatable() || RHS.isRelocatable())
      return Fail("symbol in a constant expression");
    MasmOperand Res;
    if (LHS.Sym || RHS.Sym) {
      Res.IsAbsolute = true;
      Res.Sym =
          createMasmBinaryExpr(Op, LHS.getExpr(Ctx), RHS.getExpr(Ctx), Ctx);
    } else if (!foldMasmBinary(Op, LHS.Value, RHS.Value, Res.Value, ErrMsg)) {
      return true;
    }
    LHS = Res;
    return false;
  }

  if (!foldMasmBinary(Op, LHS.Value, RHS.Value, LHS.Value, ErrMsg))
    return true;
  if (Op == MasmOperator::Sub && RHS.hasRegister())
    return Fail("A2032:invalid use of register");
  // ML.EXE: the stack pointer is no index.
  if (MasmBracketDepth && LHS.Scale &&
      (LHS.IndexReg == X86::RSP || LHS.IndexReg == X86::ESP))
    return Fail("A2032:invalid use of register");
  // ML64.EXE: in one pair of brackets, the base comes before the scaled index.
  if (is64BitMode() && MasmBracketDepth && LHS.IndexReg && LHS.Scale &&
      !LHS.BaseReg && RHS.BaseReg && !RHS.IndexReg && !LHS.HasBrackets &&
      !RHS.HasBrackets)
    return Fail("A2022:instruction operands must be the same size");

  // At most two registers, one of which can have a scale.
  if (LHS.FrameReg && RHS.FrameReg)
    return Fail("cannot use more than one local variable in memory operand");
  if (RHS.FrameReg)
    LHS.FrameReg = RHS.FrameReg;
  if ((LHS.Scale && RHS.Scale) ||
      unsigned(bool(LHS.BaseReg)) + bool(LHS.IndexReg) + bool(RHS.BaseReg) +
              bool(RHS.IndexReg) >
          2)
    // ML.EXE: a third register without a scale is a second base.
    return Fail(LHS.Scale && RHS.Scale ? "A2030:multiple index registers not "
                                         "allowed"
                : RHS.Scale            ? "A2030:multiple index registers not "
                                         "allowed"
                                       : "A2029:multiple base registers not "
                                         "allowed");
  if (RHS.IndexReg) {
    // The one without a scale is the base; so is the first of two such.
    if (RHS.BaseReg)
      LHS.BaseReg = RHS.BaseReg;
    LHS.IndexReg = RHS.IndexReg;
    LHS.Scale = RHS.Scale;
  } else if (RHS.BaseReg) {
    (LHS.BaseReg ? LHS.IndexReg : LHS.BaseReg) = RHS.BaseReg;
  }

  // ML.EXE: OFFSET x + 4[4] is an immediate; ML64.EXE does not take it.
  const bool OffsetPlusIndex = LHS.IsOffset && RHS.HasBrackets &&
                               !RHS.hasRegister() && !RHS.Sym;
  if (OffsetPlusIndex && is64BitMode())
    return Fail("A2022:instruction operands must be the same size");
  if (!OffsetPlusIndex)
    LHS.HasBrackets |= RHS.HasBrackets;
  if (LHS.Type.Name.empty() && !LHS.Type.ElementSize)
    LHS.Type = RHS.Type;
  if (!RHS.Sym)
    return false;
  if (!LHS.Sym) {
    if (Op == MasmOperator::Sub) {
      if (!RHS.IsAbsolute)
        return Fail("cannot subtract a symbol from a constant");
      LHS.Sym = MCUnaryExpr::createMinus(RHS.Sym, Ctx);
    } else {
      LHS.Sym = RHS.Sym;
    }
    LHS.SymName = RHS.SymName;
    LHS.IsAbsolute = RHS.IsAbsolute;
    LHS.IsAddress = RHS.IsAddress;
    LHS.IsOffset = RHS.IsOffset;
    return false;
  }
  if (RHS.IsAbsolute) {
    LHS.Sym = createMasmBinaryExpr(Op, LHS.Sym, RHS.Sym, Ctx);
    return false;
  }
  if (Op == MasmOperator::Add && LHS.IsAbsolute) {
    LHS.Sym = MCBinaryExpr::createAdd(RHS.Sym, LHS.Sym, Ctx);
    LHS.SymName = RHS.SymName;
    LHS.IsAbsolute = false;
    LHS.IsAddress = RHS.IsAddress;
    LHS.IsOffset = RHS.IsOffset;
    return false;
  }
  if (Op == MasmOperator::Add || LHS.IsAbsolute)
    return Fail("cannot use more than one symbol in memory operand");

  // The difference of two labels is a number, known now or at layout. ML.EXE:
  // next to a register it is a 16-bit displacement.
  if (!is64BitMode() && LHS.hasRegister() && MasmBracketDepth)
    return Fail("A2155:cannot use 16-bit register with a 32-bit address");
  LHS.Sym = MCBinaryExpr::createSub(LHS.Sym, RHS.Sym, Ctx);
  LHS.SymName = StringRef();
  LHS.IsAbsolute = true;
  LHS.IsAddress = LHS.IsOffset = false;
  LHS.Type = AsmTypeInfo();
  int64_t Difference;
  if (LHS.Sym->evaluateAsAbsolute(Difference,
                                  getStreamer().getAssemblerPtr())) {
    LHS.Sym = nullptr;
    LHS.IsAbsolute = false;
    MasmConstant Distance = MasmConstant::get(Difference);
    Distance.SizeInBytes = MasmConstant::Distance;
    foldMasmBinary(MasmOperator::Add, LHS.Value, Distance, LHS.Value, ErrMsg);
  }
  return false;
}

/// Parse an operand of MASM that is not just a register. The precedence of the
/// operators is that of constant expressions (MasmParser::parseExpression);
/// PTR, OFFSET and TYPE, and then brackets and '.', bind tighter than these.
bool X86AsmParser::parseMasmExpression(IntelExprStateMachine &SM, SMLoc &End) {
  const SMLoc StartLoc = getTok().getLoc();
  MasmOperand Res;
  MasmBracketDepth = 0;
  MasmParenDepth = 0;
  MasmBareRegister = false;
  if (parseMasmPrefix(Res, End) || parseMasmOperators(1, Res, End))
    return true;
  if (MasmBareRegister)
    return Error(StartLoc, "A2032:invalid use of register");
  // ML64.EXE: a label is a RIP-relative address.
  auto Is32 = [](MCRegister R) {
    return R && getX86MCRegisterClass(X86::GR32RegClassID).contains(R);
  };
  // ML64.EXE: after a 32-bit address, the distance of two labels is no DWORD
  // any more.
  if (is64BitMode() && (Is32(Res.BaseReg) || Is32(Res.IndexReg)))
    MasmSeen32BitAddress = true;
  if (is64BitMode() && (Is32(Res.BaseReg) || Is32(Res.IndexReg)) && Res.Sym &&
      !Res.IsAbsolute && !Res.IsOffset &&
      !getParser().isMasmExternalConstant(Res.SymName))
    return Error(StartLoc, "A2229:cannot use labels and 32-bit addressing in "
                           "the same expression");
  // ML.EXE: NOT 80000000h is fine, as an operand but not as data; PUSH takes
  // any computed constant modulo 2^32 (a literal must fit), and so does a
  // typed one (LOW 0 + 100000005h). Both as an immediate of 32 bits.
  bool Overflow = false, PushOnly = false;
  if (!is64BitMode()) {
    if (!Res.Value.fits32Bits() && !Res.Value.getType()) {
      Overflow = true;
      PushOnly = Res.Value.SizeInBytes != MasmConstant::Not;
    }
    const int64_t Value = Res.Value.getValue();
    if (!isInt<32>(Value) && !isUInt<32>(Value)) {
      MasmConstant Low = MasmConstant::get(int64_t(int32_t(Value)));
      Low.SizeInBytes = Res.Value.SizeInBytes;
      Low.Weak = Res.Value.Weak;
      Res.Value = Low;
    }
  }
  SM.setMasmOperand(Res);
  if (Overflow)
    SM.setMasmOverflow(PushOnly);
  return false;
}

/// Parse the binary operators with at least \p Precedence after an operand.
bool X86AsmParser::parseMasmOperators(unsigned Precedence, MasmOperand &Res,
                                      SMLoc &End) {
  while (true) {
    const SMLoc OpLoc = getTok().getLoc();
    const MasmOperator Op = getMasmBinaryOperator(getTok());
    if (Op == MasmOperator::None || getMasmPrecedence(Op) < Precedence)
      return false;
    consumeToken();
    MasmOperand RHS;
    StringRef ErrMsg;
    if (checkMasmRightOperand() || parseMasmPrefix(RHS, End) ||
        parseMasmOperators(getMasmPrecedence(Op) + 1, RHS, End))
      return true;
    if (combineMasmOperands(Op, Res, RHS, ErrMsg))
      return Error(OpLoc, ErrMsg);
  }
}

bool X86AsmParser::isMasmRegisterToken(const AsmToken &Tok) {
  if (Tok.isNot(AsmToken::Identifier))
    return false;
  const MCRegister Reg = MatchRegisterName(Tok.getString().lower());
  return Reg && (is64BitMode() ||
                 !getX86MCRegisterClass(X86::GR64RegClassID).contains(Reg));
}

bool X86AsmParser::checkMasmRightOperand() {
  const AsmToken &Tok = getTok();
  if (Tok.is(AsmToken::Comma))
    return Error(Tok.getLoc(), "A2008:syntax error : ,");
  if (Tok.is(AsmToken::EndOfStatement) || Tok.is(AsmToken::RParen) ||
      Tok.is(AsmToken::RBrac) ||
      (Tok.is(AsmToken::Identifier) &&
       getMasmBinaryOperator(Tok) != MasmOperator::None))
    return Error(Tok.getLoc(), "A2016:expression expected");
  return false;
}

/// Parse a prefix operator with everything that binds tighter than it, or an
/// operand without one.
bool X86AsmParser::parseMasmPrefix(MasmOperand &Res, SMLoc &End) {
  const AsmToken &Tok = getTok();
  const SMLoc OpLoc = Tok.getLoc();
  const MasmOperator Op = Tok.is(AsmToken::Minus)   ? MasmOperator::Minus
                          : Tok.is(AsmToken::Plus)  ? MasmOperator::Plus
                          : Tok.is(AsmToken::Tilde) ? MasmOperator::Not
                          : Tok.is(AsmToken::Identifier)
                              ? getMasmOperator(Tok.getString())
                              : MasmOperator::None;
  if (!isMasmPrefixOperator(Op)) {
    // ML.EXE: MOV EAX, MOD 5.
    if (Tok.is(AsmToken::Identifier) &&
        getMasmBinaryOperator(Tok) != MasmOperator::None)
      return Error(OpLoc, "A2016:expression expected");
    return parseMasmTerm(Res, End);
  }

  consumeToken();
  if (getTok().is(AsmToken::EndOfStatement))
    return Error(OpLoc, "A2081:missing operand after unary operator");
  if (parseMasmPrefix(Res, End) ||
      parseMasmOperators(getMasmPrecedence(Op) + 1, Res, End))
    return true;
  if (Res.hasRegister() || Res.HasBrackets)
    return Error(OpLoc, "register in a constant expression");
  const bool IsHighLow =
      Op == MasmOperator::High || Op == MasmOperator::Low ||
      Op == MasmOperator::HighWord || Op == MasmOperator::LowWord ||
      Op == MasmOperator::High32 || Op == MasmOperator::Low32;
  // ML.EXE: of an address, LOWWORD is its 16-bit relocation (in 32 bits).
  if (IsHighLow && Res.IsOffset) {
    switch (Op) {
    case MasmOperator::LowWord:
      if (!is64BitMode())
        return false;
      return Error(OpLoc, "A2024:invalid operand size for instruction");
    case MasmOperator::HighWord:
      return Error(OpLoc, "A2026:constant expected");
    case MasmOperator::High32:
    case MasmOperator::Low32:
      return Error(OpLoc, "A2105:HIGH and LOW require immediate operands");
    default:
      return Error(OpLoc, is64BitMode()
                              ? "A2105:HIGH and LOW require immediate operands"
                              : "A2004:symbol type conflict");
    }
  }
  if (Res.isRelocatable() && Op != MasmOperator::Plus)
    return Error(OpLoc, IsHighLow
                            ? "A2105:HIGH and LOW require immediate operands"
                            : "symbol in a constant expression");
  if (Res.Sym && Op != MasmOperator::Plus) {
    const MCExpr *Sym =
        createMasmPrefixExpr(Op, Res.getExpr(getContext()), getContext());
    Res = MasmOperand();
    Res.Sym = Sym;
    Res.IsAbsolute = true;
  } else if (!Res.Sym) {
    const MasmConstant Value = foldMasmPrefix(Op, Res.Value);
    Res = MasmOperand();
    Res.Value = Value;
  }
  return false;
}

/// Parse an operand with the operators that are about its type or address.
///  term ::= type PTR term | OFFSET term | TYPE term | SIZEOF name ...
///    | primary { [ expression ] | .field }
bool X86AsmParser::parseMasmTerm(MasmOperand &Res, SMLoc &End) {
  MCAsmParser &Parser = getParser();
  const SMLoc Loc = getTok().getLoc();
  if (getTok().is(AsmToken::Identifier)) {
    const StringRef Name = getTok().getString();
    const AsmToken &NextTok = getLexer().peekTok();
    // ML.EXE: SEG has no meaning in a flat object; SHORT is of a branch; PTR
    // needs a type before it.
    if (Name.equals_insensitive("seg") &&
        (NextTok.is(AsmToken::Identifier) || NextTok.is(AsmToken::Integer)))
      return Error(Loc, is64BitMode() ? "A2206:missing operator in expression"
                        : NextTok.is(AsmToken::Integer) ||
                                isMasmRegisterToken(NextTok)
                            ? "A2094:operand must be relocatable"
                            : "A2004:symbol type conflict");
    // ML.EXE: the data directives are no types; these need an operand.
    if (StringSwitch<bool>(Name.lower())
            .Cases({"db", "dw", "dd", "df", "dq", "dt"}, true)
            .Default(false))
      return Error(Loc, "A2008:syntax error : " + Name);
    if (Name.equals_insensitive("sizeof") && NextTok.is(AsmToken::LBrac))
      return Error(Loc, "A2081:missing operand after unary operator");
    if (NextTok.is(AsmToken::EndOfStatement) &&
        StringSwitch<bool>(Name.lower())
            .Cases({"offset", "type", "sizeof", "size"}, true)
            .Cases({"lengthof", "length", "opattr"}, true)
            .Default(false))
      return Error(Loc, "A2081:missing operand after unary operator");
    // ML.EXE: a language type is no operand.
    if (!is64BitMode() && !Parser.getContext().lookupSymbol(Name) &&
        StringSwitch<bool>(Name.lower())
            .Cases({"c", "syscall", "stdcall", "pascal", "fortran", "basic"},
                   true)
            .Default(false))
      return Error(Loc, "A2008:syntax error : " + Name);
    if (Name.equals_insensitive("short") &&
        !(StringRef(MasmMnemonic).starts_with("j") ||
          StringRef(MasmMnemonic).starts_with("loop")))
      return Error(Loc, "A2028:expression must be a code address");
    if (Name.equals_insensitive("ptr"))
      return Error(Loc, "A2016:expression expected");
    if (NextTok.is(AsmToken::Identifier) &&
        NextTok.getIdentifier().equals_insensitive("ptr") &&
        Parser.isMasmCodeType(Name)) {
      // NEAR PTR of data (not of a branch): the address as an immediate.
      consumeToken();
      End = consumeToken();
      const SMLoc OperandLoc = getTok().getLoc();
      if (parseMasmTerm(Res, End))
        return true;
      // ML64.EXE: not of a register.
      if (is64BitMode() && Res.BaseReg && !Res.IndexReg && !Res.Sym &&
          !Res.HasBrackets && !Name.equals_insensitive("near") &&
          !Name.equals_insensitive("far"))
        return Error(OperandLoc, "A2032:invalid use of register");
      if (Res.Sym && Res.IsAddress && !Res.hasRegister() && !Res.HasBrackets &&
          Res.Type.ElementSize) {
        Res.IsOffset = true;
        Res.IsAddress = false;
        Res.Type = AsmTypeInfo();
      }
      return false;
    }
    if (NextTok.is(AsmToken::Identifier) &&
        NextTok.getIdentifier().equals_insensitive("ptr")) {
      AsmTypeInfo Type;
      if (Parser.lookUpType(Name, Type))
        return Error(Loc, "unknown type");
      consumeToken();
      End = consumeToken();
      const SMLoc OperandLoc = getTok().getLoc();
      if (parseMasmTerm(Res, End))
        return true;
      // ML.EXE: not a register in brackets ([WORD PTR AX]).
      if (MasmBracketDepth && Res.BaseReg && !Res.IndexReg && !Res.Sym &&
          !Res.HasBrackets)
        return Error(OperandLoc, "A2032:invalid use of register");
      Res.Type = Type;
      return false;
    }
    // 'type BCST memory': an element for each one of the vector.
    if (NextTok.is(AsmToken::Identifier) &&
        NextTok.getIdentifier().equals_insensitive("bcst")) {
      AsmTypeInfo Type;
      if (Parser.lookUpType(Name, Type))
        return Error(Loc, "unknown type");
      consumeToken();
      End = consumeToken();
      if (parseMasmTerm(Res, End))
        return true;
      Res.Type = Type;
      MasmBroadcast = true;
      return false;
    }
    if (Name.equals_insensitive("offset")) {
      End = consumeToken();
      // ML.EXE: not of a register (ML.EXE of 32 bits: of one in brackets).
      AsmToken Next[1];
      const bool IsRegister =
          is64BitMode() && isMasmRegisterToken(getTok());
      if (IsRegister ||
          (getTok().is(AsmToken::LBrac) && getLexer().peekTokens(Next) == 1 &&
           isMasmRegisterToken(Next[0])))
        return Error(Loc, "A2098:invalid operand for OFFSET");
      if (parseMasmTerm(Res, End))
        return true;
      if (Res.FrameReg)
        return Error(Loc, "offset of a local variable is not a constant");
      if (Res.hasRegister())
        return Error(
            Loc,
            is64BitMode() &&
                    getX86MCRegisterClass(X86::GR32RegClassID)
                        .contains(Res.BaseReg ? Res.BaseReg : Res.IndexReg)
                ? "A2229:cannot use labels and 32-bit addressing in the same "
                  "expression"
                : "A2098:invalid operand for OFFSET");
      // ML64.EXE: only of an address.
      if (is64BitMode() &&
          (!Res.Sym || (Res.Sym && Parser.isMasmExternalConstant(Res.SymName))))
        return Error(Loc, "A2098:invalid operand for OFFSET");
      Res.IsOffset = Res.Sym != nullptr;
      Res.IsAddress = Res.HasBrackets = false;
      Res.Type = AsmTypeInfo();
      return false;
    }
    if (Name.equals_insensitive("imagerel")) {
      // A displacement inside brackets, an immediate (like OFFSET) otherwise.
      if (Parser.parsePrimaryExpr(Res.Sym, End, nullptr))
        return true;
      Res.SymName = Name;
      Res.IsOffset = true;
      return false;
    }
    // A type keyword alone is its size (MOV EAX, DWORD).
    if (const unsigned KeywordSize =
            StringSwitch<unsigned>(Name.lower())
                .Cases({"byte", "sbyte"}, 1)
                .Cases({"word", "sword"}, 2)
                .Cases({"dword", "sdword", "real4"}, 4)
                .Case("fword", 6)
                .Cases({"qword", "sqword", "real8", "mmword"}, 8)
                .Cases({"tbyte", "real10"}, 10)
                .Cases({"oword", "xmmword"}, 16)
                .Case("ymmword", 32)
                .Case("zmmword", 64)
                .Default(0)) {
      // (It keeps its type: TYPE (WORD) is 2.)
      Parser.lookUpType(Name, Res.Type);
      End = consumeToken();
      Res.Value = MasmConstant::get(int64_t(KeywordSize));
      return false;
    }
    // THIS type: the current location with that type, at a label of its own.
    if (Name.equals_insensitive("this") && NextTok.is(AsmToken::Identifier)) {
      consumeToken();
      const StringRef TypeName = getTok().getString();
      AsmTypeInfo Type;
      const bool IsCode = Parser.isMasmCodeType(TypeName);
      if (!IsCode && Parser.lookUpType(TypeName, Type))
        return Error(getTok().getLoc(), "A2009:syntax error in expression");
      End = consumeToken();
      MCContext &Ctx = getContext();
      MCStreamer &S = getStreamer();
      int64_t Offset = -1;
      if (const MCSection *Sec = S.getCurrentSectionOnly()) {
        MCSymbol *Here = Ctx.createTempSymbol();
        S.emitLabel(Here);
        if (Sec->getBeginSymbol())
          MCBinaryExpr::createSub(MCSymbolRefExpr::create(Here, Ctx),
                                  MCSymbolRefExpr::create(Sec->getBeginSymbol(),
                                                          Ctx),
                                  Ctx)
              ->evaluateAsAbsolute(Offset, S.getAssemblerPtr());
      }
      SmallString<16> LabelName;
      raw_svector_ostream(LabelName)
          << "$$" << format_hex_no_prefix(Offset >= 0 ? uint64_t(Offset)
                                                      : MasmThisCount, 6, true);
      ++MasmThisCount;
      MCSymbol *Label = Ctx.getOrCreateSymbol(LabelName);
      if (!Label->isDefined())
        S.emitLabel(Label);
      Res.Sym = MCSymbolRefExpr::create(Label, Ctx);
      Res.SymName = Label->getName();
      if (IsCode) {
        Res.IsOffset = true;
      } else {
        Res.IsAddress = true;
        Res.Type = Type;
      }
      return false;
    }
    // OPATTR and .TYPE: what the operand is.
    const bool IsDotType =
        getTok().is(AsmToken::Dot) && NextTok.is(AsmToken::Identifier) &&
        NextTok.getIdentifier().equals_insensitive("type");
    if (Name.equals_insensitive("opattr") ||
        Name.equals_insensitive(".type") || IsDotType) {
      consumeToken();
      if (IsDotType)
        consumeToken();
      MasmOperand Operand;
      MCRegister Reg;
      SMLoc RegLoc = getTok().getLoc(), RegEnd;
      if (getTok().is(AsmToken::Identifier) &&
          !ParseRegister(Reg, RegLoc, RegEnd, /*RestoreOnFailure=*/true)) {
        End = RegEnd;
        Res.Value = MasmConstant::get(int64_t(0x30));
        return false;
      }
      if (parseMasmTerm(Operand, End))
        return true;
      unsigned Attr;
      const MCSymbol *Sym = nullptr;
      if (const auto *Ref = dyn_cast_or_null<MCSymbolRefExpr>(Operand.Sym))
        Sym = &Ref->getSymbol();
      const bool IsExternal =
          Sym && (static_cast<const MCSymbolCOFF *>(Sym)->isExternal() ||
                  Parser.isMasmExternalConstant(Operand.SymName));
      if (Sym && Sym->isUndefined() && !IsExternal)
        Attr = 0;
      else if (Operand.BaseReg && !Operand.IndexReg && !Operand.HasBrackets &&
               !Operand.Sym && !Operand.Value.Magnitude)
        Attr = 0x30;
      else if (Operand.IsOffset)
        Attr = 0x26;
      else if (Operand.HasBrackets || Operand.hasRegister())
        Attr = Operand.Sym ? 0x2a : 0x22;
      else if (Operand.IsAddress)
        Attr = Operand.Type.ElementSize ? 0x2a : 0x25;
      else if (Operand.Sym)
        Attr = 0x24;
      else
        Attr = Operand.FieldType.ElementSize ? 0 : 0x24;
      if (IsExternal && Attr)
        Attr |= 0x80;
      Res.Value = MasmConstant::get(int64_t(Attr));
      return false;
    }
    if (Name.equals_insensitive("type") && NextTok.is(AsmToken::Identifier) &&
        Parser.isMasmCodeType(NextTok.getIdentifier())) {
      int64_t Value;
      bool Found;
      if (Parser.parseMasmSizeOperator(Value, Found))
        return true;
      Res.Value = MasmConstant::get(Value);
      End = getTok().getLoc();
      return false;
    }
    if (Name.equals_insensitive("type") && NextTok.is(AsmToken::Identifier) &&
        NextTok.getIdentifier().equals_insensitive("type")) {
      // TYPE TYPE x is TYPE x.
      End = consumeToken();
      if (parseMasmTerm(Res, End))
        return true;
      goto Postfix;
    }
    if (Name.equals_insensitive("type")) {
      End = consumeToken();
      MCRegister Reg;
      SMLoc RegLoc = getTok().getLoc(), RegEnd;
      MasmOperand Operand;
      unsigned Size;
      if (getTok().is(AsmToken::Identifier) &&
          !ParseRegister(Reg, RegLoc, RegEnd, /*RestoreOnFailure=*/true)) {
        End = RegEnd;
        Size = RegSizeInBits(*getContext().getRegisterInfo(), Reg) / 8;
      } else if (parseMasmTerm(Operand, End)) {
        return true;
      } else {
        Size = Operand.Type.ElementSize ? Operand.Type.ElementSize
                                        : Operand.FieldType.ElementSize;
        // ML64.EXE: the type of a near label is 0FF08h, that of a constant 0.
        if (!Size && Operand.IsAddress)
          Size = is64BitMode() ? 0xFF08 : 0xFF04;
      }
      Res.Value = MasmConstant::get(int64_t(Size));
      return false;
    }
    const bool IsLength = Name.equals_insensitive("length") ||
                          Name.equals_insensitive("lengthof");
    if (IsLength || Name.equals_insensitive("size") ||
        Name.equals_insensitive("sizeof")) {
      const bool IsFirstOnly = !Name.ends_with_insensitive("of");
      // ML.EXE: not of a number or a string; a language type is a keyword.
      if (NextTok.is(AsmToken::String) || NextTok.is(AsmToken::Integer) ||
          isMasmRegisterToken(NextTok))
        return Error(NextTok.getLoc(), "A2009:syntax error in expression");
      if (!is64BitMode() && NextTok.is(AsmToken::Identifier) &&
          StringSwitch<bool>(NextTok.getString().lower())
              .Cases({"c", "syscall", "stdcall", "pascal"}, true)
              .Cases({"fortran", "basic"}, true)
              .Default(false))
        return Error(NextTok.getLoc(),
                     "A2008:syntax error : " + NextTok.getString());
      // ML.EXE: LENGTH and LENGTHOF are of data, not of a type.
      if (IsLength && NextTok.is(AsmToken::Identifier)) {
        AsmTypeInfo Type;
        const MCSymbol *Sym =
            getContext().lookupSymbol(NextTok.getIdentifier());
        if (!Parser.lookUpType(NextTok.getIdentifier(), Type) &&
            (!Sym || Sym->isUndefined()) &&
            !Parser.lookUpType(NextTok.getIdentifier(), Type))
          return Error(NextTok.getLoc(), "A2143:expected data label");
      }
      // ML.EXE: of a constant of EXTERN, its value.
      if (NextTok.is(AsmToken::Identifier) &&
          Parser.isMasmExternalConstant(NextTok.getIdentifier())) {
        End = consumeToken();
        return parseMasmTerm(Res, End);
      }
      // ML.EXE: of a name; of a variable not in parentheses.
      if (NextTok.is(AsmToken::LBrac))
        return Error(NextTok.getLoc(),
                     "A2081:missing operand after unary operator");
      if (NextTok.is(AsmToken::LParen)) {
        AsmToken Next[2];
        if (getLexer().peekTokens(Next) == 2 &&
            Next[1].is(AsmToken::Identifier)) {
          AsmTypeInfo Type;
          if (Parser.lookUpType(Next[1].getIdentifier(), Type))
            return Error(NextTok.getLoc(), "A2009:syntax error in expression");
        }
      }
      int64_t Value;
      bool Found;
      if (Parser.parseMasmSizeOperator(Value, Found))
        return true;
      if (Found) {
        End = getTok().getLoc();
      } else {
        End = consumeToken();
        MasmOperand Operand;
        if (parseMasmTerm(Operand, End))
          return true;
        const AsmTypeInfo &Type = Operand.Type;
        Value = IsFirstOnly ? Type.FirstLength : Type.Length;
        if (!IsLength)
          Value = IsFirstOnly ? Value * Type.ElementSize : Type.Size;
        if (!Type.ElementSize)
          return Error(Loc, "expression has unknown type", SMRange(Loc, End));
      }
      Res.Value = MasmConstant::get(Value);
      // SIZEOF s[1] is the memory at SIZEOF s + 1.
      goto Postfix;
    }
  }

  if (parseMasmPrimary(Res, End))
    return true;
Postfix:
  while (true) {
    const AsmToken &Tok = getTok();
    if (Tok.is(AsmToken::LBrac)) {
      // 'name[...]' is an element of the variable.
      const SMLoc BracketLoc = Tok.getLoc();
      MasmOperand Index;
      StringRef ErrMsg;
      if (parseMasmBrackets(Index, End))
        return true;
      // ML.EXE: a constant with a constant index is a constant.
      if (!is64BitMode() && !Res.Sym && !Res.hasRegister() &&
          !Res.HasBrackets && !Res.IsAddress && !Index.Sym &&
          !Index.hasRegister()) {
        foldMasmBinary(MasmOperator::Add, Res.Value, Index.Value, Res.Value,
                       ErrMsg);
        continue;
      }
      if (combineMasmOperands(MasmOperator::Add, Res, Index, ErrMsg))
        return Error(BracketLoc, ErrMsg);
      Res.Type.Length = Res.Type.FirstLength = 1;
      Res.Type.Size = Res.Type.ElementSize;
    } else if (Tok.is(AsmToken::LParen)) {
      // ML.EXE: 'term (expr)' is the sum, in brackets and outside.
      const SMLoc ParenLoc = Tok.getLoc();
      MasmOperand Group;
      StringRef ErrMsg;
      if (parseMasmParens(Group, End))
        return true;
      Res.HasBrackets |= Group.HasBrackets;
      if (!Res.Sym && !Res.hasRegister() && !Res.HasBrackets &&
          !Res.IsAddress && !Group.Sym && !Group.hasRegister()) {
        foldMasmBinary(MasmOperator::Add, Res.Value, Group.Value, Res.Value,
                       ErrMsg);
        continue;
      }
      if (combineMasmOperands(MasmOperator::Add, Res, Group, ErrMsg))
        return Error(ParenLoc, ErrMsg);
      Res.Type.Length = Res.Type.FirstLength = 1;
      Res.Type.Size = Res.Type.ElementSize;
    } else if (Tok.is(AsmToken::Dot) ||
               ((Tok.is(AsmToken::Identifier) || Tok.is(AsmToken::Real)) &&
                Tok.getString().starts_with("."))) {
      if (parseMasmField(Res, End))
        return true;
    } else {
      return false;
    }
  }
}

bool X86AsmParser::parseMasmBrackets(MasmOperand &Res, SMLoc &End) {
  consumeToken();
  ++MasmBracketDepth;
  const SMLoc Start = getTok().getLoc();
  const char *const NoBracket = "A2207:missing right parenthesis in expression";
  if (getTok().is(AsmToken::EndOfStatement))
    return Error(Start, NoBracket);
  if (getTok().is(AsmToken::RBrac))
    return Error(Start, "A2016:expression expected");
  if (parseMasmPrefix(Res, End) || parseMasmOperators(1, Res, End))
    return true;
  --MasmBracketDepth;
  if (getTok().isNot(AsmToken::RBrac)) {
    const AsmToken &Tok = getTok();
    if (Tok.is(AsmToken::EndOfStatement) || Tok.is(AsmToken::RParen))
      return Error(Tok.getLoc(), NoBracket);
    if (Tok.is(AsmToken::Identifier) || Tok.is(AsmToken::Integer))
      return Error(Tok.getLoc(), "A2206:missing operator in expression");
    if (Tok.is(AsmToken::Comma))
      return Error(Tok.getLoc(), takesMoreMasmOperands()
                                     ? NoBracket
                                     : "A2008:syntax error : ,");
    return Error(Tok.getLoc(), "expected ']' in expression");
  }
  // ML64.EXE: no brackets in brackets, and a parameter or LOCAL is not in
  // brackets alone.
  if (is64BitMode() &&
      (Res.HasBrackets || (Res.FrameReg && !Res.BaseReg && !Res.IndexReg)))
    return Error(Start, "A2009:syntax error in expression");
  // ML64.EXE: an OFFSET is not an address (LEA takes it).
  if (is64BitMode() && Res.IsOffset && Res.hasRegister() &&
      !Res.SymName.equals_insensitive("imagerel") && MasmMnemonic != "lea")
    return Error(Start, "A2022:instruction operands must be the same size");
  End = consumeToken();
  Res.HasBrackets = true;
  return false;
}

/// ML.EXE: a group in parentheses: a register in it is no error, ']' does not close it.
bool X86AsmParser::parseMasmParens(MasmOperand &Res, SMLoc &End) {
  End = consumeToken();
  ++MasmParenDepth;
  const SMLoc Start = getTok().getLoc();
  const char *const NoParen = "A2207:missing right parenthesis in expression";
  if (getTok().is(AsmToken::EndOfStatement))
    return Error(Start, NoParen);
  const bool Failed =
      getTok().is(AsmToken::RParen)
          ? Error(getTok().getLoc(), "A2016:expression expected")
          : parseMasmPrefix(Res, End) || parseMasmOperators(1, Res, End);
  --MasmParenDepth;
  if (Failed)
    return true;
  const AsmToken &Tok = getTok();
  if (Tok.is(AsmToken::EndOfStatement) || Tok.is(AsmToken::RBrac))
    return Error(Tok.getLoc(), NoParen);
  if (Tok.is(AsmToken::Identifier) || Tok.is(AsmToken::Integer))
    return Error(Tok.getLoc(), "A2206:missing operator in expression");
  if (Tok.is(AsmToken::Comma))
    return Error(Tok.getLoc(), takesMoreMasmOperands()
                                   ? NoParen
                                   : "A2008:syntax error : ,");
  if (Tok.isNot(AsmToken::RParen))
    return Error(Tok.getLoc(), "expected ')' in expression");
  End = consumeToken();
  return false;
}

/// Parse '.field', which adds the offset of the field and has its type. MASM
/// allows spaces around the dot; '.1' lexes as a real number.
bool X86AsmParser::parseMasmField(MasmOperand &Res, SMLoc &End) {
  MCAsmParser &Parser = getParser();
  if (getTok().is(AsmToken::Dot))
    End = consumeToken();
  const AsmToken Tok = getTok();
  StringRef Path = Tok.getString();
  Path.consume_front(".");
  const bool HasTrailingDot = Path.consume_back(".");
  AsmFieldInfo Info;
  if (Tok.is(AsmToken::Real) || Tok.is(AsmToken::Integer)) {
    // ML.EXE: not after brackets.
    if (Res.HasBrackets)
      return Error(Tok.getLoc(), "A2166:structure field expected");
    if (Path.getAsInteger(10, Info.Offset))
      return Error(Tok.getLoc(), "Unexpected offset");
  } else if (Tok.isNot(AsmToken::Identifier)) {
    return Error(Tok.getLoc(), "Unexpected token type!");
  } else if (const MCSymbol *Base =
                 Res.Sym && !Res.SymName.empty() && Res.Type.Name.empty() &&
                         !Res.hasRegister() && !Res.HasBrackets
                     ? getContext().lookupSymbol(Res.SymName)
                     : nullptr;
             Base && Base->isUndefined() && !Base->isVariable() &&
             !Parser.isMasmExternalConstant(Res.SymName)) {
    // ML.EXE: a name not yet defined has no fields.
    return Error(Tok.getLoc(), "A2006:undefined symbol : " + Res.SymName);
  } else if (const StringRef Qualifier = Path.split('.').first;
             Path.contains('.') && !Res.HasBrackets && !Res.hasRegister() &&
             Parser.isMasmLaterStruct(Qualifier)) {
    // ML.EXE: in name.S.field, a STRUCT S defined further down is unknown.
    return Error(Tok.getLoc(), "A2006:undefined symbol : " + Qualifier);
  } else if (Parser.lookUpField(Res.Type.Name, Path, Info) &&
             Parser.lookUpField(Res.SymName, Path, Info) &&
             Parser.lookUpField(Path, Info)) {
    // ML.EXE: a name that is no field is unknown; a number is no field.
    const StringRef Last = Path.rsplit('.').second.empty()
                               ? StringRef(Path)
                               : Path.rsplit('.').second;
    if (Last.empty() || isDigit(Last.front()))
      return Error(Tok.getLoc(), "A2166:structure field expected");
    // (In name.S.field, the first part that is neither a field nor a type.)
    const StringRef First = Path.split('.').first;
    AsmFieldInfo FirstInfo;
    AsmTypeInfo FirstType;
    if (Path.contains('.') && !First.empty() && !isDigit(First.front()) &&
        Parser.lookUpType(First, FirstType) &&
        Parser.lookUpField(Res.Type.Name, First, FirstInfo) &&
        Parser.lookUpField(Res.SymName, First, FirstInfo) &&
        Parser.lookUpField(First, FirstInfo))
      return Error(Tok.getLoc(), "A2006:undefined symbol : " + First);
    return Error(Tok.getLoc(), "A2006:undefined symbol : " + Last);
  }
  End = consumeToken();
  if (HasTrailingDot)
    getLexer().UnLex(AsmToken(AsmToken::Dot, "."));
  StringRef ErrMsg;
  foldMasmBinary(MasmOperator::Add, Res.Value,
                 MasmConstant::get(int64_t(Info.Offset)), Res.Value, ErrMsg);
  // The offset of a field in a constant expression has no type.
  (Res.Sym || Res.hasRegister() || Res.HasBrackets ? Res.Type : Res.FieldType) =
      Info.Type;
  // (Outside brackets: in them it is an address; ML64.EXE also after them.)
  Res.HasField =
      MasmBracketDepth == 0 && !(Res.HasBrackets && is64BitMode());
  return false;
}

///  primary ::= number | string | symbol | register | type name | parameter
///    | ( expression ) | [ expression ]
bool X86AsmParser::parseMasmPrimary(MasmOperand &Res, SMLoc &End) {
  MCAsmParser &Parser = getParser();
  const AsmToken Tok = getTok();
  const SMLoc Loc = Tok.getLoc();
  switch (Tok.getKind()) {
  default:
    return Error(Loc, "unknown token in expression");
  case AsmToken::Error:
    return Error(getLexer().getErrLoc(), getLexer().getErr());
  case AsmToken::LParen:
    return parseMasmParens(Res, End);
  case AsmToken::LBrac:
    return parseMasmBrackets(Res, End);
  case AsmToken::Integer:
  case AsmToken::BigNum:
    if (Tok.getAPIntVal().getActiveBits() > (is64BitMode() ? 64 : 32))
      return Error(Loc, "literal value out of range for an expression");
    Res.Value =
        MasmConstant(/*Negative=*/false, Tok.getAPIntVal().getZExtValue());
    End = consumeToken();
    return false;
  case AsmToken::At:
  case AsmToken::Dollar:
  case AsmToken::String:
    break;
  case AsmToken::Identifier: {
    const StringRef Name = Tok.getString();
    const size_t Dot = Name.find('.');
    if (Dot != StringRef::npos && Dot != 0) {
      // 'name.field': parse the name alone.
      consumeToken();
      const StringRef Field = Name.substr(Dot);
      getLexer().UnLex(
          AsmToken(Field == "." ? AsmToken::Dot : AsmToken::Identifier, Field));
      getLexer().UnLex(AsmToken(AsmToken::Identifier, Name.take_front(Dot)));
      return parseMasmPrimary(Res, End);
    }

    int64_t Offset;
    if (!Parser.lookUpMasmFrameVariable(Name, Offset, Res.Type)) {
      Res.FrameReg = is64BitMode() ? X86::RBP : X86::EBP;
      Res.Value = MasmConstant::get(Offset);
      Res.SymName = Name;
      End = consumeToken();
      return false;
    }
    bool IsRecordExpr;
    if (Parser.parseMasmRecordExpr(Offset, IsRecordExpr))
      return true;
    if (IsRecordExpr) {
      Res.Value = MasmConstant::get(Offset);
      End = getTok().getLoc();
      return false;
    }

    SMLoc RegLoc = Loc;
    if (!ParseRegister(Res.BaseReg, RegLoc, End, /*RestoreOnFailure=*/true)) {
      if (!MasmBracketDepth && !MasmParenDepth)
        return Error(Loc, "unexpected register in expression");
      // ML.EXE: outside brackets a register in parentheses is the whole operand, or in PTR [...].
      MasmBareRegister |= !MasmBracketDepth;
      return false;
    }

    if (!Parser.lookUpType(Name, Res.FieldType)) {
      // The size of the type, or the offset of a field.
      End = consumeToken();
      const StringRef TypeName = Res.FieldType.Name;
      if (getTok().is(AsmToken::Dot) ||
          (getTok().is(AsmToken::Identifier) &&
           getTok().getString().starts_with("."))) {
        Res.Type.Name = TypeName;
        if (parseMasmField(Res, End))
          return true;
        Res.Type = AsmTypeInfo();
        return false;
      }
      Res.Value = MasmConstant::get(int64_t(Res.FieldType.Size));
      return false;
    }
    break;
  }
  }

  if (Parser.expandMasmForwardText())
    return parseMasmPrefix(Res, End);

  const MCExpr *Expr;
  if (Parser.parsePrimaryExpr(Expr, End, &Res.Type))
    return true;
  if (const auto *Sum = dyn_cast<MCBinaryExpr>(Expr)) {
    const auto *Offset = dyn_cast<MCConstantExpr>(Sum->getRHS());
    if (Offset && Sum->getOpcode() == MCBinaryExpr::Add) {
      Res.Value = MasmConstant::get(*Offset);
      Expr = Sum->getLHS();
    }
  }
  if (const auto *Constant = dyn_cast<MCConstantExpr>(Expr)) {
    Res.Value = MasmConstant::get(*Constant);
    return false;
  }
  Res.Sym = Expr;
  Res.SymName = Tok.getString();
  Res.IsAddress = !Parser.isMasmExternalConstant(Res.SymName);
  return false;
}

// Check if current intel expression append after an operand.
// Like: [Operand][Intel Expression]
void X86AsmParser::tryParseOperandIdx(AsmToken::TokenKind PrevTK,
                                      IntelExprStateMachine &SM) {
  if (PrevTK != AsmToken::RBrac)
    return;

  SM.setAppendAfterOperand();
}

bool X86AsmParser::ParseIntelExpression(IntelExprStateMachine &SM, SMLoc &End) {
  MCAsmParser &Parser = getParser();
  if (Parser.isParsingMasm())
    return parseMasmExpression(SM, End);
  StringRef ErrMsg;
  SMLoc StartLoc = Parser.getTok().getLoc();

  AsmToken::TokenKind PrevTK = AsmToken::Error;

  if (getContext().getObjectFileInfo()->isPositionIndependent())
    SM.setPIC();

  bool Done = false;
  while (!Done) {
    // Get a fresh reference on each loop iteration in case the previous
    // iteration moved the token storage during UnLex().
    const AsmToken &Tok = Parser.getTok();

    bool UpdateLocLex = true;
    AsmToken::TokenKind TK = getLexer().getKind();

    switch (TK) {
    default:
      if ((Done = SM.isValidEndState()))
        break;
      return Error(Tok.getLoc(), "unknown token in expression");
    case AsmToken::Error:
      return Error(getLexer().getErrLoc(), getLexer().getErr());
      break;
    case AsmToken::Real:
      // DotOperator: [ebx].0
      UpdateLocLex = false;
      if (ParseIntelDotOperator(SM, End))
        return true;
      break;
    case AsmToken::String:
    case AsmToken::At:
    case AsmToken::Identifier: {
      SMLoc IdentLoc = Tok.getLoc();
      StringRef Identifier = Tok.getString();
      UpdateLocLex = false;
      MCRegister Reg;
      if (Tok.is(AsmToken::Identifier) &&
          !ParseRegister(Reg, IdentLoc, End, /*RestoreOnFailure=*/true)) {
        if (SM.onRegister(Reg, ErrMsg))
          return Error(SM.getErrorLoc(IdentLoc), ErrMsg);
        break;
      }
      // Operator synonymous ("not", "or" etc.)
      bool ParseError = false;
      if (ParseIntelNamedOperator(Identifier, SM, ParseError, End)) {
        if (ParseError)
          return true;
        break;
      }
      // Symbol reference, when parsing assembly content
      InlineAsmIdentifierInfo Info;
      AsmFieldInfo FieldInfo;
      const MCExpr *Val;
      if (isParsingMSInlineAsm()) {
        // MS Dot Operator expression
        if (Identifier.contains('.') &&
            (PrevTK == AsmToken::RBrac || PrevTK == AsmToken::RParen)) {
          if (ParseIntelDotOperator(SM, End))
            return true;
          break;
        }
      }
      if (isParsingMSInlineAsm()) {
        // MS InlineAsm operators (TYPE/LENGTH/SIZE)
        if (unsigned OpKind = IdentifyIntelInlineAsmOperator(Identifier)) {
          if (int64_t Val = ParseIntelInlineAsmOperator(OpKind)) {
            if (SM.onInteger(Val, ErrMsg))
              return Error(SM.getErrorLoc(IdentLoc), ErrMsg);
          } else {
            return true;
          }
          break;
        }
        // MS InlineAsm identifier
        // Call parseIdentifier() to combine @ with the identifier behind it.
        if (TK == AsmToken::At && Parser.parseIdentifier(Identifier))
          return Error(IdentLoc, "expected identifier");
        if (ParseIntelInlineAsmIdentifier(Val, Identifier, Info, false, End))
          return true;
        else if (SM.onIdentifierExpr(Val, Identifier, Info, FieldInfo.Type,
                                     true, ErrMsg))
          return Error(SM.getErrorLoc(IdentLoc), ErrMsg);
        break;
      }
      if (getParser().parsePrimaryExpr(Val, End, &FieldInfo.Type)) {
        return Error(Tok.getLoc(), "Unexpected identifier!");
      } else if (SM.onIdentifierExpr(Val, Identifier, Info, FieldInfo.Type,
                                     false, ErrMsg)) {
        return Error(SM.getErrorLoc(IdentLoc), ErrMsg);
      }
      break;
    }
    case AsmToken::Integer: {
      // Look for 'b' or 'f' following an Integer as a directional label
      SMLoc Loc = getTok().getLoc();
      int64_t IntVal = getTok().getIntVal();
      End = consumeToken();
      UpdateLocLex = false;
      if (getLexer().getKind() == AsmToken::Identifier) {
        StringRef IDVal = getTok().getString();
        if (IDVal == "f" || IDVal == "b") {
          MCSymbol *Sym =
              getContext().getDirectionalLocalSymbol(IntVal, IDVal == "b");
          auto Variant = X86::S_None;
          const MCExpr *Val =
              MCSymbolRefExpr::create(Sym, Variant, getContext());
          if (IDVal == "b" && Sym->isUndefined())
            return Error(Loc, "invalid reference to undefined symbol");
          StringRef Identifier = Sym->getName();
          InlineAsmIdentifierInfo Info;
          AsmTypeInfo Type;
          if (SM.onIdentifierExpr(Val, Identifier, Info, Type,
                                  isParsingMSInlineAsm(), ErrMsg))
            return Error(SM.getErrorLoc(Loc), ErrMsg);
          End = consumeToken();
        } else {
          if (SM.onInteger(IntVal, ErrMsg))
            return Error(SM.getErrorLoc(Loc), ErrMsg);
        }
      } else {
        if (SM.onInteger(IntVal, ErrMsg))
          return Error(SM.getErrorLoc(Loc), ErrMsg);
      }
      break;
    }
    case AsmToken::Plus:
      if (SM.onPlus(ErrMsg))
        return Error(getTok().getLoc(), ErrMsg);
      break;
    case AsmToken::Minus:
      if (SM.onMinus(getTok().getLoc(), ErrMsg))
        return Error(SM.getErrorLoc(getTok().getLoc()), ErrMsg);
      break;
    case AsmToken::Tilde:   SM.onNot(); break;
    case AsmToken::Star:    SM.onStar(); break;
    case AsmToken::Slash:   SM.onDivide(); break;
    case AsmToken::Percent: SM.onMod(); break;
    case AsmToken::Pipe:    SM.onOr(); break;
    case AsmToken::Caret:   SM.onXor(); break;
    case AsmToken::Amp:     SM.onAnd(); break;
    case AsmToken::LessLess:
                            SM.onLShift(); break;
    case AsmToken::GreaterGreater:
                            SM.onRShift(); break;
    case AsmToken::LBrac:
      if (SM.onLBrac())
        return Error(Tok.getLoc(), "unexpected bracket encountered");
      tryParseOperandIdx(PrevTK, SM);
      break;
    case AsmToken::RBrac:
      if (SM.onRBrac(ErrMsg)) {
        return Error(SM.getErrorLoc(Tok.getLoc()), ErrMsg);
      }
      break;
    case AsmToken::LParen:  SM.onLParen(); break;
    case AsmToken::RParen:
      if (SM.onRParen(ErrMsg)) {
        return Error(SM.getErrorLoc(Tok.getLoc()), ErrMsg);
      }
      break;
    }
    if (SM.hadError())
      return Error(Tok.getLoc(), "unknown token in expression");

    if (!Done && UpdateLocLex)
      End = consumeToken();

    PrevTK = TK;
  }
  StringRef ValueErr;
  if (SM.checkValue(ValueErr))
    return Error(StartLoc, ValueErr);
  return false;
}

void X86AsmParser::RewriteIntelExpression(IntelExprStateMachine &SM,
                                          SMLoc Start, SMLoc End) {
  SMLoc Loc = Start;
  unsigned ExprLen = End.getPointer() - Start.getPointer();
  // Skip everything before a symbol displacement (if we have one)
  if (SM.getSym() && !SM.isOffsetOperator()) {
    StringRef SymName = SM.getSymName();
    if (unsigned Len = SymName.data() - Start.getPointer())
      InstInfo->AsmRewrites->emplace_back(AOK_Skip, Start, Len);
    Loc = SMLoc::getFromPointer(SymName.data() + SymName.size());
    ExprLen = End.getPointer() - (SymName.data() + SymName.size());
    // If we have only a symbol than there's no need for complex rewrite,
    // simply skip everything after it
    if (!(SM.getBaseReg() || SM.getIndexReg() || SM.getImm())) {
      if (ExprLen)
        InstInfo->AsmRewrites->emplace_back(AOK_Skip, Loc, ExprLen);
      return;
    }
  }
  // Build an Intel Expression rewrite
  StringRef BaseRegStr;
  StringRef IndexRegStr;
  StringRef OffsetNameStr;
  if (SM.getBaseReg())
    BaseRegStr = X86IntelInstPrinter::getRegisterName(SM.getBaseReg());
  if (SM.getIndexReg())
    IndexRegStr = X86IntelInstPrinter::getRegisterName(SM.getIndexReg());
  if (SM.isOffsetOperator())
    OffsetNameStr = SM.getSymName();
  // Emit it
  IntelExpr Expr(BaseRegStr, IndexRegStr, SM.getScale(), OffsetNameStr,
                 SM.getImm(), SM.isMemExpr());
  InstInfo->AsmRewrites->emplace_back(Loc, ExprLen, Expr);
}

// Inline assembly may use variable names with namespace alias qualifiers.
bool X86AsmParser::ParseIntelInlineAsmIdentifier(
    const MCExpr *&Val, StringRef &Identifier, InlineAsmIdentifierInfo &Info,
    bool IsUnevaluatedOperand, SMLoc &End, bool IsParsingOffsetOperator) {
  MCAsmParser &Parser = getParser();
  assert(isParsingMSInlineAsm() && "Expected to be parsing inline assembly.");
  Val = nullptr;

  StringRef LineBuf(Identifier.data());
  SemaCallback->LookupInlineAsmIdentifier(LineBuf, Info, IsUnevaluatedOperand);

  const AsmToken &Tok = Parser.getTok();
  SMLoc Loc = Tok.getLoc();

  // Advance the token stream until the end of the current token is
  // after the end of what the frontend claimed.
  const char *EndPtr = Tok.getLoc().getPointer() + LineBuf.size();
  do {
    End = Tok.getEndLoc();
    getLexer().Lex();
  } while (End.getPointer() < EndPtr);
  Identifier = LineBuf;

  // The frontend should end parsing on an assembler token boundary, unless it
  // failed parsing.
  assert((End.getPointer() == EndPtr ||
          Info.isKind(InlineAsmIdentifierInfo::IK_Invalid)) &&
          "frontend claimed part of a token?");

  // If the identifier lookup was unsuccessful, assume that we are dealing with
  // a label.
  if (Info.isKind(InlineAsmIdentifierInfo::IK_Invalid)) {
    StringRef InternalName =
      SemaCallback->LookupInlineAsmLabel(Identifier, getSourceManager(),
                                         Loc, false);
    assert(InternalName.size() && "We should have an internal name here.");
    // Push a rewrite for replacing the identifier name with the internal name,
    // unless we are parsing the operand of an offset operator
    if (!IsParsingOffsetOperator)
      InstInfo->AsmRewrites->emplace_back(AOK_Label, Loc, Identifier.size(),
                                          InternalName);
    else
      Identifier = InternalName;
  } else if (Info.isKind(InlineAsmIdentifierInfo::IK_EnumVal))
    return false;
  // Create the symbol reference.
  MCSymbol *Sym = getContext().getOrCreateSymbol(Identifier);
  auto Variant = X86::S_None;
  Val = MCSymbolRefExpr::create(Sym, Variant, getParser().getContext());
  return false;
}

//ParseRoundingModeOp - Parse AVX-512 rounding mode operand
bool X86AsmParser::ParseRoundingModeOp(SMLoc Start, OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  const AsmToken &Tok = Parser.getTok();
  // Eat "{" and mark the current place.
  const SMLoc consumedToken = consumeToken();
  if (Tok.isNot(AsmToken::Identifier))
    return Error(Tok.getLoc(), "Expected an identifier after {");
  if (Tok.getIdentifier().starts_with("r")) {
    int rndMode = StringSwitch<int>(Tok.getIdentifier())
      .Case("rn", X86::STATIC_ROUNDING::TO_NEAREST_INT)
      .Case("rd", X86::STATIC_ROUNDING::TO_NEG_INF)
      .Case("ru", X86::STATIC_ROUNDING::TO_POS_INF)
      .Case("rz", X86::STATIC_ROUNDING::TO_ZERO)
      .Default(-1);
    if (-1 == rndMode)
      return Error(Tok.getLoc(), "Invalid rounding mode.");
     Parser.Lex();  // Eat "r*" of r*-sae
    if (!getLexer().is(AsmToken::Minus))
      return Error(Tok.getLoc(), "Expected - at this point");
    Parser.Lex();  // Eat "-"
    Parser.Lex();  // Eat the sae
    if (!getLexer().is(AsmToken::RCurly))
      return Error(Tok.getLoc(), "Expected } at this point");
    SMLoc End = Tok.getEndLoc();
    Parser.Lex();  // Eat "}"
    const MCExpr *RndModeOp =
      MCConstantExpr::create(rndMode, Parser.getContext());
    Operands.push_back(X86Operand::CreateImm(RndModeOp, Start, End));
    return false;
  }
  if (Tok.getIdentifier() == "sae") {
    Parser.Lex();  // Eat the sae
    if (!getLexer().is(AsmToken::RCurly))
      return Error(Tok.getLoc(), "Expected } at this point");
    Parser.Lex();  // Eat "}"
    Operands.push_back(X86Operand::CreateToken("{sae}", consumedToken));
    return false;
  }
  return Error(Tok.getLoc(), "unknown token in expression");
}

/// Parse condtional flags for CCMP/CTEST, e.g {dfv=of,sf,zf,cf} right after
/// mnemonic.
bool X86AsmParser::parseCFlagsOp(OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  AsmToken Tok = Parser.getTok();
  const SMLoc Start = Tok.getLoc();
  if (!Tok.is(AsmToken::LCurly))
    return Error(Tok.getLoc(), "Expected { at this point");
  Parser.Lex(); // Eat "{"
  Tok = Parser.getTok();
  if (Tok.getIdentifier().lower() != "dfv")
    return Error(Tok.getLoc(), "Expected dfv at this point");
  Parser.Lex(); // Eat "dfv"
  Tok = Parser.getTok();
  if (!Tok.is(AsmToken::Equal))
    return Error(Tok.getLoc(), "Expected = at this point");
  Parser.Lex(); // Eat "="

  Tok = Parser.getTok();
  SMLoc End;
  if (Tok.is(AsmToken::RCurly)) {
    End = Tok.getEndLoc();
    Operands.push_back(X86Operand::CreateImm(
        MCConstantExpr::create(0, Parser.getContext()), Start, End));
    Parser.Lex(); // Eat "}"
    return false;
  }
  unsigned CFlags = 0;
  for (unsigned I = 0; I < 4; ++I) {
    Tok = Parser.getTok();
    unsigned CFlag = StringSwitch<unsigned>(Tok.getIdentifier().lower())
                         .Case("of", 0x8)
                         .Case("sf", 0x4)
                         .Case("zf", 0x2)
                         .Case("cf", 0x1)
                         .Default(~0U);
    if (CFlag == ~0U)
      return Error(Tok.getLoc(), "Invalid conditional flags");

    if (CFlags & CFlag)
      return Error(Tok.getLoc(), "Duplicated conditional flag");
    CFlags |= CFlag;

    Parser.Lex(); // Eat one conditional flag
    Tok = Parser.getTok();
    if (Tok.is(AsmToken::RCurly)) {
      End = Tok.getEndLoc();
      Operands.push_back(X86Operand::CreateImm(
          MCConstantExpr::create(CFlags, Parser.getContext()), Start, End));
      Parser.Lex(); // Eat "}"
      return false;
    } else if (I == 3) {
      return Error(Tok.getLoc(), "Expected } at this point");
    } else if (Tok.isNot(AsmToken::Comma)) {
      return Error(Tok.getLoc(), "Expected } or , at this point");
    }
    Parser.Lex(); // Eat ","
  }
  llvm_unreachable("Unexpected control flow");
}

/// Parse the '.' operator.
bool X86AsmParser::ParseIntelDotOperator(IntelExprStateMachine &SM,
                                         SMLoc &End) {
  const AsmToken &Tok = getTok();
  AsmFieldInfo Info;

  // Drop the optional '.'.
  StringRef DotDispStr = Tok.getString();
  DotDispStr.consume_front(".");
  bool TrailingDot = false;

  // .Imm gets lexed as a real.
  if (Tok.is(AsmToken::Real)) {
    APInt DotDisp;
    if (DotDispStr.getAsInteger(10, DotDisp))
      return Error(Tok.getLoc(), "Unexpected offset");
    Info.Offset = DotDisp.getZExtValue();
  } else if (isParsingMSInlineAsm() && Tok.is(AsmToken::Identifier)) {
    TrailingDot = DotDispStr.consume_back(".");
    const std::pair<StringRef, StringRef> BaseMember = DotDispStr.split('.');
    const StringRef Base = BaseMember.first, Member = BaseMember.second;
    if (getParser().lookUpField(SM.getType(), DotDispStr, Info) &&
        getParser().lookUpField(SM.getSymName(), DotDispStr, Info) &&
        getParser().lookUpField(DotDispStr, Info) &&
        (!SemaCallback ||
         SemaCallback->LookupInlineAsmField(Base, Member, Info.Offset)))
      return Error(Tok.getLoc(), "Unable to lookup field reference!");
  } else {
    return Error(Tok.getLoc(), "Unexpected token type!");
  }

  // Eat the DotExpression and update End
  End = SMLoc::getFromPointer(DotDispStr.data());
  const char *DotExprEndLoc = DotDispStr.data() + DotDispStr.size();
  while (Tok.getLoc().getPointer() < DotExprEndLoc)
    Lex();
  if (TrailingDot)
    getLexer().UnLex(AsmToken(AsmToken::Dot, "."));
  SM.addImm(Info.Offset);
  SM.setTypeInfo(Info.Type);
  return false;
}

/// Parse the 'offset' operator.
/// This operator is used to specify the location of a given operand
bool X86AsmParser::ParseIntelOffsetOperator(const MCExpr *&Val, StringRef &ID,
                                            InlineAsmIdentifierInfo &Info,
                                            SMLoc &End) {
  // Eat offset, mark start of identifier.
  SMLoc Start = Lex().getLoc();
  ID = getTok().getString();
  if (!isParsingMSInlineAsm()) {
    if ((getTok().isNot(AsmToken::Identifier) &&
         getTok().isNot(AsmToken::String)) ||
        getParser().parsePrimaryExpr(Val, End, nullptr))
      return Error(Start, "unexpected token!");
  } else if (ParseIntelInlineAsmIdentifier(Val, ID, Info, false, End, true)) {
    return Error(Start, "unable to lookup expression");
  } else if (Info.isKind(InlineAsmIdentifierInfo::IK_EnumVal)) {
    return Error(Start, "offset operator cannot yet handle constants");
  }
  return false;
}

// Query a candidate string for being an Intel assembly operator
// Report back its kind, or IOK_INVALID if does not evaluated as a known one
unsigned X86AsmParser::IdentifyIntelInlineAsmOperator(StringRef Name) {
  return StringSwitch<unsigned>(Name)
      .Cases({"TYPE", "type"}, IOK_TYPE)
      .Cases({"SIZE", "size"}, IOK_SIZE)
      .Cases({"LENGTH", "length"}, IOK_LENGTH)
      .Default(IOK_INVALID);
}

/// Parse the 'LENGTH', 'TYPE' and 'SIZE' operators.  The LENGTH operator
/// returns the number of elements in an array.  It returns the value 1 for
/// non-array variables.  The SIZE operator returns the size of a C or C++
/// variable.  A variable's size is the product of its LENGTH and TYPE.  The
/// TYPE operator returns the size of a C or C++ type or variable. If the
/// variable is an array, TYPE returns the size of a single element.
unsigned X86AsmParser::ParseIntelInlineAsmOperator(unsigned OpKind) {
  MCAsmParser &Parser = getParser();
  const AsmToken &Tok = Parser.getTok();
  Parser.Lex(); // Eat operator.

  const MCExpr *Val = nullptr;
  InlineAsmIdentifierInfo Info;
  SMLoc Start = Tok.getLoc(), End;
  StringRef Identifier = Tok.getString();
  if (ParseIntelInlineAsmIdentifier(Val, Identifier, Info,
                                    /*IsUnevaluatedOperand=*/true, End))
    return 0;

  if (!Info.isKind(InlineAsmIdentifierInfo::IK_Var)) {
    Error(Start, "unable to lookup expression");
    return 0;
  }

  unsigned CVal = 0;
  switch(OpKind) {
  default: llvm_unreachable("Unexpected operand kind!");
  case IOK_LENGTH: CVal = Info.Var.Length; break;
  case IOK_SIZE: CVal = Info.Var.Size; break;
  case IOK_TYPE: CVal = Info.Var.Type; break;
  }

  return CVal;
}

bool X86AsmParser::ParseIntelMemoryOperandSize(unsigned &Size,
                                               StringRef *SizeStr) {
  Size = StringSwitch<unsigned>(getTok().getString())
             .Cases({"BYTE", "byte"}, 8)
             .Cases({"WORD", "word"}, 16)
             .Cases({"DWORD", "dword"}, 32)
             .Cases({"FLOAT", "float"}, 32)
             .Cases({"LONG", "long"}, 32)
             .Cases({"FWORD", "fword"}, 48)
             .Cases({"DOUBLE", "double"}, 64)
             .Cases({"QWORD", "qword"}, 64)
             .Cases({"MMWORD", "mmword"}, 64)
             .Cases({"XWORD", "xword"}, 80)
             .Cases({"TBYTE", "tbyte"}, 80)
             .Cases({"XMMWORD", "xmmword"}, 128)
             // MASM's OWORD (cmpxchg16b oword ptr [rcx]).
             .Cases({"OWORD", "oword"}, getParser().isParsingMasm() ? 128 : 0)
             .Cases({"YMMWORD", "ymmword"}, 256)
             .Cases({"ZMMWORD", "zmmword"}, 512)
             .Default(0);
  // MASM: a type without PTR is its size (MOV EAX, DWORD).
  if (Size && getParser().isParsingMasm() &&
      !getLexer().peekTok().getString().equals_insensitive("ptr"))
    Size = 0;
  if (Size) {
    if (SizeStr)
      *SizeStr = getTok().getString();
    const AsmToken &Tok = Lex(); // Eat operand size (e.g., byte, word).
    if (!(Tok.getString() == "PTR" || Tok.getString() == "ptr"))
      return Error(Tok.getLoc(), "Expected 'PTR' or 'ptr' token!");
    Lex(); // Eat ptr.
  }
  return false;
}

bool X86AsmParser::parseIntelOperand(OperandVector &Operands, StringRef Name) {
  MCAsmParser &Parser = getParser();
  Parser.expandMasmForwardText();
  const AsmToken &Tok = Parser.getTok();
  SMLoc Start, End;

  // NEAR PTR and FAR PTR of a branch; of data, see parseMasmTerm.
  const std::string LowerName = Name.lower();
  const bool IsBranch = StringRef(LowerName).starts_with("j") ||
                        StringRef(LowerName).starts_with("call") ||
                        StringRef(LowerName).starts_with("loop");
  if ((IsBranch || !Parser.isParsingMasm()) && Tok.is(AsmToken::Identifier) &&
      Parser.isMasmCodeType(Tok.getString()) &&
      getLexer().peekTok().getString().equals_insensitive("ptr")) {
    const bool IsDistance = StringSwitch<bool>(Tok.getString().lower())
                                .Cases({"near", "far", "near32", "far32"}, true)
                                .Case("proc", true)
                                .Default(false);
    Parser.Lex();
    Parser.Lex();
    MasmNearBranch = true;
    // ML64.EXE: a type of code is not of a register.
    MCRegister Reg;
    SMLoc RS, RE;
    if (Parser.isParsingMasm() && is64BitMode() && !IsDistance &&
        Tok.is(AsmToken::Identifier) &&
        !ParseRegister(Reg, RS, RE, /*RestoreOnFailure=*/true))
      return Error(RS, "A2032:invalid use of register");
  }

  // Parse optional Size directive.
  unsigned Size;
  StringRef SizeStr;
  if (ParseIntelMemoryOperandSize(Size, &SizeStr))
    return true;
  bool PtrInOperand = bool(Size);

  Start = Tok.getLoc();

  // Rounding mode operand.
  if (getLexer().is(AsmToken::LCurly))
    return ParseRoundingModeOp(Start, Operands);

  // Register operand.
  MCRegister RegNo;
  if (Tok.is(AsmToken::Identifier) && !parseRegister(RegNo, Start, End)) {
    if (RegNo == X86::RIP)
      return Error(Start, "rip can only be used as a base register");
    // A Register followed by ':' is considered a segment override
    if (Tok.isNot(AsmToken::Colon)) {
      if (PtrInOperand) {
        if (!Parser.isParsingMasm())
          return Error(Start, "expected memory operand after 'ptr', "
                              "found register operand instead");

        // If we are parsing MASM, we are allowed to cast registers to their own
        // sizes, but not to other types.
        uint16_t RegSize =
            RegSizeInBits(*getContext().getRegisterInfo(), RegNo);
        if (RegSize == 0)
          return Error(
              Start,
              "cannot cast register '" +
                  StringRef(getContext().getRegisterInfo()->getName(RegNo)) +
                  "'; its size is not easily defined.");
        if (RegSize != Size)
          return Error(
              Start,
              std::to_string(RegSize) + "-bit register '" +
                  StringRef(getContext().getRegisterInfo()->getName(RegNo)) +
                  "' cannot be used as a " + std::to_string(Size) + "-bit " +
                  SizeStr.upper());
      }
      Operands.push_back(X86Operand::CreateReg(RegNo, Start, End));
      return false;
    }
    // An alleged segment override. check if we have a valid segment register
    if (!getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(RegNo))
      return Error(Start, "invalid segment register");
    // Eat ':' and update Start location
    Start = Lex().getLoc();
  }

  // Immediates and Memory
  // ML.EXE: a 32/64-bit or segment register in parentheses as the whole operand is it.
  if (Parser.isParsingMasm() && Tok.is(AsmToken::LParen)) {
    AsmToken Peeked[12];
    const size_t Read = getLexer().peekTokens(Peeked, /*SkipSpace=*/true);
    size_t Extra = 0;
    while (Extra < Read && Peeked[Extra].is(AsmToken::LParen))
      ++Extra;
    const size_t Open = 1 + Extra;
    // (Open parentheses with the current one, the register, Open ones.)
    const size_t After = 2 * Open;
    const bool Whole =
        Read >= After && Peeked[Open - 1].is(AsmToken::Identifier) &&
        all_of(ArrayRef(Peeked).slice(Open, Open), [](const AsmToken &T) {
          return T.is(AsmToken::RParen);
        }) &&
        (Read == After || Peeked[After].is(AsmToken::EndOfStatement) ||
         Peeked[After].is(AsmToken::Comma));
    if (Whole) {
      const MCRegister Parsed =
          MatchRegisterName(Peeked[Open - 1].getString().lower());
      const bool IsRegister =
          getX86MCRegisterClass(X86::GR32RegClassID).contains(Parsed) ||
          getX86MCRegisterClass(X86::GR64RegClassID).contains(Parsed) ||
          getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(Parsed);
      if (IsRegister) {
        for (unsigned I = 0; I != After + 1; ++I)
          End = consumeToken();
        Operands.push_back(X86Operand::CreateReg(Parsed, Start, End));
        return false;
      }
    }
  }
  IntelExprStateMachine SM;
  if (ParseIntelExpression(SM, End))
    return true;
  // ML.EXE: a segment and the offset of a field (no address).
  if (Parser.isParsingMasm() && RegNo &&
      getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(RegNo) &&
      SM.isMasmField()) {
    // (In 32 bits, a segment register assumed to ERROR comes first.)
    const MCRegister Segments[] = {X86::ES, X86::CS, X86::SS,
                                   X86::DS, X86::FS, X86::GS};
    for (unsigned I = 0; I != 6; ++I)
      if (!is64BitMode() && !SM.isMasmFieldBracketed() &&
          Segments[I] == RegNo && Parser.isMasmSegmentError(I))
        return Error(Start, "A2108:use of register assumed to ERROR");
    return Error(Start, "A2027:operand must be a memory expression");
  }

  if (isParsingMSInlineAsm())
    RewriteIntelExpression(SM, Start, Tok.getLoc());

  int64_t Imm = SM.getImm();
  const MCExpr *Disp = SM.getSym();
  const MCExpr *ImmDisp = MCConstantExpr::create(Imm, getContext());
  if (Disp && Imm)
    Disp = MCBinaryExpr::createAdd(Disp, ImmDisp, getContext());
  if (!Disp)
    Disp = ImmDisp;

  // MASM: LEA of an OFFSET expression addresses the symbol itself (ML64.EXE
  // encodes 'lea r10, OFFSET sym' RIP-relative, like 'lea r10, sym').
  bool MasmLeaOffset = Parser.isParsingMasm() && SM.isOffsetOperator() &&
                       Name.equals_insensitive("lea");

  // RegNo != 0 specifies a valid segment register,
  // and we are parsing a segment override
  if (!SM.isMemExpr() && !RegNo && !MasmLeaOffset) {
    if (isParsingMSInlineAsm() && SM.isOffsetOperator()) {
      const InlineAsmIdentifierInfo &Info = SM.getIdentifierInfo();
      if (Info.isKind(InlineAsmIdentifierInfo::IK_Var)) {
        // Disp includes the address of a variable; make sure this is recorded
        // for later handling.
        Operands.push_back(X86Operand::CreateImm(Disp, Start, End,
                                                 SM.getSymName(), Info.Var.Decl,
                                                 Info.Var.IsGlobalLV));
        return false;
      }
      if (Info.isKind(InlineAsmIdentifierInfo::IK_Label)) {
        // A function: its symbol is not the name in the source (x86: '_f').
        Operands.push_back(X86Operand::CreateImm(
            Disp, Start, End, SM.getSymName(), Info.Label.Decl,
            /*GlobalRef=*/true));
        return false;
      }
    }

    Operands.push_back(X86Operand::CreateImm(Disp, Start, End));
    if (Parser.isParsingMasm()) {
      // An address, a distance and HIGH or LOW have the full size in ML64.EXE
      // only, but a type that is too large for the operand is an error.
      const bool IsExternal =
          SM.getSym() && Parser.isMasmExternalConstant(SM.getSymName());
      const unsigned Size = IsExternal ? 4 : SM.getMasmImmSize();
      auto &ImmOp = static_cast<X86Operand &>(*Operands.back()).Imm;
      if (getTargetOptions().X86MasmEncoding || Size == 2 || Size == 4)
        ImmOp.MasmSize = Size;
      ImmOp.MasmType = SM.getMasmType();
      ImmOp.MasmWeak = SM.isMasmWeak();
      ImmOp.MasmTrunc = SM.isMasmTrunc();
      ImmOp.MasmWide = SM.isMasmWide();
      ImmOp.MasmOverflow32 = SM.isMasmOverflow32();
      ImmOp.MasmNot = SM.isMasmNot();
      ImmOp.MasmDistance = SM.isMasmDistance();
      ImmOp.MasmNeg = SM.isMasmNeg();
    }
    return false;
  }

  StringRef ErrMsg;
  MCRegister BaseReg = SM.getBaseReg();
  MCRegister IndexReg = SM.getIndexReg();
  if (IndexReg && BaseReg == X86::RIP)
    BaseReg = MCRegister();
  if (MCRegister FrameReg = SM.getFrameReg()) {
    // ML64.EXE: x[rcx] is [rbp+rcx+offset].
    if (BaseReg && IndexReg)
      return Error(Start, "too many registers with a local variable");
    if (BaseReg)
      IndexReg = BaseReg;
    BaseReg = FrameReg;
  }
  unsigned Scale = SM.getScale();
  if (!PtrInOperand)
    Size = SM.getElementSize() << 3;

  if (Scale == 0 && BaseReg != X86::ESP && BaseReg != X86::RSP &&
      (IndexReg == X86::ESP || IndexReg == X86::RSP))
    std::swap(BaseReg, IndexReg);

  // If BaseReg is a vector register and IndexReg is not, swap them unless
  // Scale was specified in which case it would be an error.
  if (Scale == 0 &&
      !(getX86MCRegisterClass(X86::VR128XRegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::VR256XRegClassID).contains(IndexReg) ||
        getX86MCRegisterClass(X86::VR512RegClassID).contains(IndexReg)) &&
      (getX86MCRegisterClass(X86::VR128XRegClassID).contains(BaseReg) ||
       getX86MCRegisterClass(X86::VR256XRegClassID).contains(BaseReg) ||
       getX86MCRegisterClass(X86::VR512RegClassID).contains(BaseReg)))
    std::swap(BaseReg, IndexReg);

  if (Scale != 0 &&
      getX86MCRegisterClass(X86::GR16RegClassID).contains(IndexReg))
    return Error(Start, "16-bit addresses cannot have a scale");

  // If there was no explicit scale specified, change it to 1.
  if (Scale == 0)
    Scale = 1;

  // If this is a 16-bit addressing mode with the base and index in the wrong
  // order, swap them so CheckBaseRegAndIndexRegAndScale doesn't fail. It is
  // shared with att syntax where order matters.
  if ((BaseReg == X86::SI || BaseReg == X86::DI) &&
      (IndexReg == X86::BX || IndexReg == X86::BP))
    std::swap(BaseReg, IndexReg);

  if ((BaseReg || IndexReg) &&
      CheckBaseRegAndIndexRegAndScale(BaseReg, IndexReg, Scale, is64BitMode(),
                                      ErrMsg))
    return Error(Start, ErrMsg);
  bool IsUnconditionalBranch =
      Name.equals_insensitive("jmp") || Name.equals_insensitive("call");
  if (isParsingMSInlineAsm())
    return CreateMemForMSInlineAsm(RegNo, Disp, BaseReg, IndexReg, Scale,
                                   IsUnconditionalBranch && is64BitMode(),
                                   Start, End, Size, SM.getSymName(),
                                   SM.getIdentifierInfo(), Operands);

  // When parsing x64 MS-style assembly, all non-absolute references to a named
  // variable default to RIP-relative.
  MCRegister DefaultBaseReg;
  bool MaybeDirectBranchDest = true;

  if (Parser.isParsingMasm()) {
    // RIP-relative addressing has no index register: [sym+rax*8] stays an
    // absolute disp32 + SIB (ML64.EXE: jmp qword ptr [tbl+rax*8] = ff 24 c5 +
    // ADDR32); a RIP default here dropped the index (or asserted).
    if (is64BitMode() && !IndexReg &&
        !(SM.getSym() && Parser.isMasmExternalConstant(SM.getSymName())) &&
        (PtrInOperand || SM.getElementSize() > 0 ||
         (MasmLeaOffset && !BaseReg))) {
      DefaultBaseReg = X86::RIP;
    }
    if (IsUnconditionalBranch) {
      if (PtrInOperand) {
        MaybeDirectBranchDest = false;
        if (is64BitMode() && !IndexReg)
          DefaultBaseReg = X86::RIP;
      } else if (!BaseReg && !IndexReg && Disp &&
                 Disp->getKind() == MCExpr::SymbolRef) {
        if (is64BitMode()) {
          if (SM.getSize() == 8) {
            MaybeDirectBranchDest = false;
            DefaultBaseReg = X86::RIP;
          }
        } else {
          if (SM.getSize() == 4 || SM.getSize() == 2)
            MaybeDirectBranchDest = false;
        }
      }
    }
  } else if (IsUnconditionalBranch) {
    // Treat `call [offset fn_ref]` (or `jmp`) syntax as an error.
    if (!PtrInOperand && SM.isOffsetOperator())
      return Error(
          Start, "`OFFSET` operator cannot be used in an unconditional branch");
    if (PtrInOperand || SM.isBracketUsed())
      MaybeDirectBranchDest = false;
  }

  if (CheckDispOverflow(BaseReg, IndexReg, Disp, Start))
    return true;

  // ML64.EXE (X86MasmEncoding): an untyped 'name:' label (LABEL class, see
  // MasmParser) without PTR is an address constant, with or without
  // brackets, when it is a source operand (not of lea or a branch):
  // mov rax, lab(+c) = 48 b8 + ADDR64, mov eax, lab / add eax, lab = imm32 +
  // ADDR32; the forms ML64 rejects are diagnosed in emitInstruction. A label
  // defined after the use is handled at layout for mov r32/r64
  // (X86AsmBackend: a relaxable RIP load turned into the immediate form).
  if (Parser.isParsingMasm() && getTargetOptions().X86MasmEncoding &&
      is64BitMode() && !PtrInOperand && !BaseReg && !IndexReg && !RegNo &&
      (Operands.size() >= 2 || Name.equals_insensitive("push")) &&
      !Name.equals_insensitive("lea") && !Name.starts_with_insensitive("j") &&
      !Name.starts_with_insensitive("call") &&
      !Name.starts_with_insensitive("loop")) {
    const MCExpr *E = Disp;
    if (const auto *BE = dyn_cast<MCBinaryExpr>(E))
      if ((BE->getOpcode() == MCBinaryExpr::Add ||
           BE->getOpcode() == MCBinaryExpr::Sub) &&
          isa<MCConstantExpr>(BE->getRHS()))
        E = BE->getLHS();
    if (const auto *SRE = dyn_cast<MCSymbolRefExpr>(E)) {
      const auto &Sym = static_cast<const MCSymbolCOFF &>(SRE->getSymbol());
      if (!SRE->getSpecifier() && Sym.isDefined() && !Sym.isTemporary() &&
          getContext().getObjectFileType() == MCContext::IsCOFF &&
          Sym.getClass() == COFF::IMAGE_SYM_CLASS_LABEL) {
        MasmLabelImm = SRE->getSymbol().getName();
        Operands.push_back(X86Operand::CreateImm(Disp, Start, End));
        return false;
      }
      if (!SRE->getSpecifier() && Sym.isUndefined() && !Sym.isTemporary() &&
          Name.equals_insensitive("mov") && Operands.size() == 2)
        MasmFwdLabelMov = true;
    }
  }

  if ((BaseReg || IndexReg || RegNo || DefaultBaseReg))
    Operands.push_back(X86Operand::CreateMem(
        getPointerWidth(), RegNo, Disp, BaseReg, IndexReg, Scale, Start, End,
        Size, DefaultBaseReg, /*SymName=*/StringRef(), /*OpDecl=*/nullptr,
        /*FrontendSize=*/0, /*UseUpRegs=*/false, MaybeDirectBranchDest));
  else
    Operands.push_back(X86Operand::CreateMem(
        getPointerWidth(), Disp, Start, End, Size, /*SymName=*/StringRef(),
        /*OpDecl=*/nullptr, /*FrontendSize=*/0, /*UseUpRegs=*/false,
        MaybeDirectBranchDest));
  return false;
}

bool X86AsmParser::parseATTOperand(OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  switch (getLexer().getKind()) {
  case AsmToken::Dollar: {
    // $42 or $ID -> immediate.
    SMLoc Start = Parser.getTok().getLoc(), End;
    Parser.Lex();
    const MCExpr *Val;
    // This is an immediate, so we should not parse a register. Do a precheck
    // for '%' to supercede intra-register parse errors.
    SMLoc L = Parser.getTok().getLoc();
    if (check(getLexer().is(AsmToken::Percent), L,
              "expected immediate expression") ||
        getParser().parseExpression(Val, End) ||
        check(isa<X86MCExpr>(Val), L, "expected immediate expression"))
      return true;
    Operands.push_back(X86Operand::CreateImm(Val, Start, End));
    return false;
  }
  case AsmToken::LCurly: {
    SMLoc Start = Parser.getTok().getLoc();
    return ParseRoundingModeOp(Start, Operands);
  }
  default: {
    // This a memory operand or a register. We have some parsing complications
    // as a '(' may be part of an immediate expression or the addressing mode
    // block. This is complicated by the fact that an assembler-level variable
    // may refer either to a register or an immediate expression.

    SMLoc Loc = Parser.getTok().getLoc(), EndLoc;
    const MCExpr *Expr = nullptr;
    MCRegister Reg;
    if (getLexer().isNot(AsmToken::LParen)) {
      // No '(' so this is either a displacement expression or a register.
      if (Parser.parseExpression(Expr, EndLoc))
        return true;
      if (auto *RE = dyn_cast<X86MCExpr>(Expr)) {
        // Segment Register. Reset Expr and copy value to register.
        Expr = nullptr;
        Reg = RE->getReg();

        // Check the register.
        if (Reg == X86::EIZ || Reg == X86::RIZ)
          return Error(
              Loc, "%eiz and %riz can only be used as index registers",
              SMRange(Loc, EndLoc));
        if (Reg == X86::RIP)
          return Error(Loc, "%rip can only be used as a base register",
                       SMRange(Loc, EndLoc));
        // Return register that are not segment prefixes immediately.
        if (!Parser.parseOptionalToken(AsmToken::Colon)) {
          Operands.push_back(X86Operand::CreateReg(Reg, Loc, EndLoc));
          return false;
        }
        if (!getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(Reg))
          return Error(Loc, "invalid segment register");
        // Accept a '*' absolute memory reference after the segment. Place it
        // before the full memory operand.
        if (getLexer().is(AsmToken::Star))
          Operands.push_back(X86Operand::CreateToken("*", consumeToken()));
      }
    }
    // This is a Memory operand.
    return ParseMemOperand(Reg, Expr, Loc, EndLoc, Operands);
  }
  }
}

// X86::COND_INVALID if not a recognized condition code or alternate mnemonic,
// otherwise the EFLAGS Condition Code enumerator.
X86::CondCode X86AsmParser::ParseConditionCode(StringRef CC) {
  return StringSwitch<X86::CondCode>(CC)
      .Case("o", X86::COND_O)            // Overflow
      .Case("no", X86::COND_NO)          // No Overflow
      .Cases({"b", "nae"}, X86::COND_B)  // Below/Neither Above nor Equal
      .Cases({"ae", "nb"}, X86::COND_AE) // Above or Equal/Not Below
      .Cases({"e", "z"}, X86::COND_E)    // Equal/Zero
      .Cases({"ne", "nz"}, X86::COND_NE) // Not Equal/Not Zero
      .Cases({"be", "na"}, X86::COND_BE) // Below or Equal/Not Above
      .Cases({"a", "nbe"}, X86::COND_A)  // Above/Neither Below nor Equal
      .Case("s", X86::COND_S)            // Sign
      .Case("ns", X86::COND_NS)          // No Sign
      .Cases({"p", "pe"}, X86::COND_P)   // Parity/Parity Even
      .Cases({"np", "po"}, X86::COND_NP) // No Parity/Parity Odd
      .Cases({"l", "nge"}, X86::COND_L)  // Less/Neither Greater nor Equal
      .Cases({"ge", "nl"}, X86::COND_GE) // Greater or Equal/Not Less
      .Cases({"le", "ng"}, X86::COND_LE) // Less or Equal/Not Greater
      .Cases({"g", "nle"}, X86::COND_G)  // Greater/Neither Less nor Equal
      .Default(X86::COND_INVALID);
}

// true on failure, false otherwise
// If no {z} mark was found - Parser doesn't advance
bool X86AsmParser::ParseZ(std::unique_ptr<X86Operand> &Z, SMLoc StartLoc) {
  MCAsmParser &Parser = getParser();
  // Assuming we are just pass the '{' mark, quering the next token
  // Searched for {z}, but none was found. Return false, as no parsing error was
  // encountered
  if (!(getLexer().is(AsmToken::Identifier) &&
        (getLexer().getTok().getIdentifier() == "z")))
    return false;
  Parser.Lex(); // Eat z
  // Query and eat the '}' mark
  if (!getLexer().is(AsmToken::RCurly))
    return Error(getLexer().getLoc(), "Expected } at this point");
  Parser.Lex(); // Eat '}'
  // Assign Z with the {z} mark operand
  Z = X86Operand::CreateToken("{z}", StartLoc);
  return false;
}

// true on failure, false otherwise
bool X86AsmParser::HandleAVX512Operand(OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  if (getLexer().is(AsmToken::LCurly)) {
    // Eat "{" and mark the current place.
    const SMLoc consumedToken = consumeToken();
    // Distinguish {1to<NUM>} from {%k<NUM>}.
    if(getLexer().is(AsmToken::Integer)) {
      // Parse memory broadcasting ({1to<NUM>}).
      if (getLexer().getTok().getIntVal() != 1)
        return TokError("Expected 1to<NUM> at this point");
      StringRef Prefix = getLexer().getTok().getString();
      Parser.Lex(); // Eat first token of 1to8
      if (!getLexer().is(AsmToken::Identifier))
        return TokError("Expected 1to<NUM> at this point");
      // Recognize only reasonable suffixes.
      SmallVector<char, 5> BroadcastVector;
      StringRef BroadcastString = (Prefix + getLexer().getTok().getIdentifier())
                                      .toStringRef(BroadcastVector);
      if (!BroadcastString.starts_with("1to"))
        return TokError("Expected 1to<NUM> at this point");
      const char *BroadcastPrimitive =
          StringSwitch<const char *>(BroadcastString)
              .Case("1to2", "{1to2}")
              .Case("1to4", "{1to4}")
              .Case("1to8", "{1to8}")
              .Case("1to16", "{1to16}")
              .Case("1to32", "{1to32}")
              .Default(nullptr);
      if (!BroadcastPrimitive)
        return TokError("Invalid memory broadcast primitive.");
      Parser.Lex(); // Eat trailing token of 1toN
      if (!getLexer().is(AsmToken::RCurly))
        return TokError("Expected } at this point");
      Parser.Lex();  // Eat "}"
      Operands.push_back(X86Operand::CreateToken(BroadcastPrimitive,
                                                 consumedToken));
      // No AVX512 specific primitives can pass
      // after memory broadcasting, so return.
      return false;
    } else {
      // Parse either {k}{z}, {z}{k}, {k} or {z}
      // last one have no meaning, but GCC accepts it
      // Currently, we're just pass a '{' mark
      std::unique_ptr<X86Operand> Z;
      if (ParseZ(Z, consumedToken))
        return true;
      // Reaching here means that parsing of the allegadly '{z}' mark yielded
      // no errors.
      // Query for the need of further parsing for a {%k<NUM>} mark
      if (!Z || getLexer().is(AsmToken::LCurly)) {
        SMLoc StartLoc = Z ? consumeToken() : consumedToken;
        // Parse an op-mask register mark ({%k<NUM>}), which is now to be
        // expected
        MCRegister RegNo;
        SMLoc RegLoc;
        if (!parseRegister(RegNo, RegLoc, StartLoc) &&
            getX86MCRegisterClass(X86::VK1RegClassID).contains(RegNo)) {
          if (RegNo == X86::K0)
            return Error(RegLoc, "Register k0 can't be used as write mask");
          if (!getLexer().is(AsmToken::RCurly))
            return Error(getLexer().getLoc(), "Expected } at this point");
          Operands.push_back(X86Operand::CreateToken("{", StartLoc));
          Operands.push_back(
              X86Operand::CreateReg(RegNo, StartLoc, StartLoc));
          Operands.push_back(X86Operand::CreateToken("}", consumeToken()));
        } else
          return Error(getLexer().getLoc(),
                        "Expected an op-mask register at this point");
        // {%k<NUM>} mark is found, inquire for {z}
        if (getLexer().is(AsmToken::LCurly) && !Z) {
          // Have we've found a parsing error, or found no (expected) {z} mark
          // - report an error
          if (ParseZ(Z, consumeToken()) || !Z)
            return Error(getLexer().getLoc(),
                         "Expected a {z} mark at this point");

        }
        // '{z}' on its own is meaningless, hence should be ignored.
        // on the contrary - have it been accompanied by a K register,
        // allow it.
        if (Z)
          Operands.push_back(std::move(Z));
      }
    }
  }
  return false;
}

/// Returns false if okay and true if there was an overflow.
bool X86AsmParser::CheckDispOverflow(MCRegister BaseReg, MCRegister IndexReg,
                                     const MCExpr *Disp, SMLoc Loc) {
  // If the displacement is a constant, check overflows. For 64-bit addressing,
  // gas requires isInt<32> and otherwise reports an error. For others, gas
  // reports a warning and allows a wider range. E.g. gas allows
  // [-0xffffffff,0xffffffff] for 32-bit addressing (e.g. Linux kernel uses
  // `leal -__PAGE_OFFSET(%ecx),%esp` where __PAGE_OFFSET is 0xc0000000).
  if (BaseReg || IndexReg) {
    if (auto CE = dyn_cast<MCConstantExpr>(Disp)) {
      auto Imm = CE->getValue();
      bool Is64 =
          getX86MCRegisterClass(X86::GR64RegClassID).contains(BaseReg) ||
          getX86MCRegisterClass(X86::GR64RegClassID).contains(IndexReg);
      bool Is16 = getX86MCRegisterClass(X86::GR16RegClassID).contains(BaseReg);
      if (Is64) {
        if (!isInt<32>(Imm))
          return Error(Loc, "displacement " + Twine(Imm) +
                                " is not within [-2147483648, 2147483647]");
      } else if (!Is16) {
        if (!isUInt<32>(Imm < 0 ? -uint64_t(Imm) : uint64_t(Imm))) {
          Warning(Loc, "displacement " + Twine(Imm) +
                           " shortened to 32-bit signed " +
                           Twine(static_cast<int32_t>(Imm)));
        }
      } else if (!isUInt<16>(Imm < 0 ? -uint64_t(Imm) : uint64_t(Imm))) {
        Warning(Loc, "displacement " + Twine(Imm) +
                         " shortened to 16-bit signed " +
                         Twine(static_cast<int16_t>(Imm)));
      }
    }
  }
  return false;
}

/// ParseMemOperand: 'seg : disp(basereg, indexreg, scale)'.  The '%ds:' prefix
/// has already been parsed if present. disp may be provided as well.
bool X86AsmParser::ParseMemOperand(MCRegister SegReg, const MCExpr *Disp,
                                   SMLoc StartLoc, SMLoc EndLoc,
                                   OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  SMLoc Loc;
  // Based on the initial passed values, we may be in any of these cases, we are
  // in one of these cases (with current position (*)):

  //   1. seg : * disp  (base-index-scale-expr)
  //   2. seg : *(disp) (base-index-scale-expr)
  //   3. seg :       *(base-index-scale-expr)
  //   4.        disp  *(base-index-scale-expr)
  //   5.      *(disp)  (base-index-scale-expr)
  //   6.             *(base-index-scale-expr)
  //   7.  disp *
  //   8. *(disp)

  // If we do not have an displacement yet, check if we're in cases 4 or 6 by
  // checking if the first object after the parenthesis is a register (or an
  // identifier referring to a register) and parse the displacement or default
  // to 0 as appropriate.
  auto isAtMemOperand = [this]() {
    if (this->getLexer().isNot(AsmToken::LParen))
      return false;
    AsmToken Buf[2];
    StringRef Id;
    auto TokCount = this->getLexer().peekTokens(Buf, true);
    if (TokCount == 0)
      return false;
    switch (Buf[0].getKind()) {
    case AsmToken::Percent:
    case AsmToken::Comma:
      return true;
    // These lower cases are doing a peekIdentifier.
    case AsmToken::At:
    case AsmToken::Dollar:
      if ((TokCount > 1) &&
          (Buf[1].is(AsmToken::Identifier) || Buf[1].is(AsmToken::String)) &&
          (Buf[0].getLoc().getPointer() + 1 == Buf[1].getLoc().getPointer()))
        Id = StringRef(Buf[0].getLoc().getPointer(),
                       Buf[1].getIdentifier().size() + 1);
      break;
    case AsmToken::Identifier:
    case AsmToken::String:
      Id = Buf[0].getIdentifier();
      break;
    default:
      return false;
    }
    // We have an ID. Check if it is bound to a register.
    if (!Id.empty()) {
      MCSymbol *Sym = this->getContext().getOrCreateSymbol(Id);
      if (Sym->isVariable()) {
        auto V = Sym->getVariableValue();
        return isa<X86MCExpr>(V);
      }
    }
    return false;
  };

  if (!Disp) {
    // Parse immediate if we're not at a mem operand yet.
    if (!isAtMemOperand()) {
      if (Parser.parseTokenLoc(Loc) || Parser.parseExpression(Disp, EndLoc))
        return true;
      assert(!isa<X86MCExpr>(Disp) && "Expected non-register here.");
    } else {
      // Disp is implicitly zero if we haven't parsed it yet.
      Disp = MCConstantExpr::create(0, Parser.getContext());
    }
  }

  // We are now either at the end of the operand or at the '(' at the start of a
  // base-index-scale-expr.

  if (!parseOptionalToken(AsmToken::LParen)) {
    if (!SegReg)
      Operands.push_back(
          X86Operand::CreateMem(getPointerWidth(), Disp, StartLoc, EndLoc));
    else
      Operands.push_back(X86Operand::CreateMem(getPointerWidth(), SegReg, Disp,
                                               0, 0, 1, StartLoc, EndLoc));
    return false;
  }

  // If we reached here, then eat the '(' and Process
  // the rest of the memory operand.
  MCRegister BaseReg, IndexReg;
  unsigned Scale = 1;
  SMLoc BaseLoc = getLexer().getLoc();
  const MCExpr *E;
  StringRef ErrMsg;

  // Parse BaseReg if one is provided.
  if (getLexer().isNot(AsmToken::Comma) && getLexer().isNot(AsmToken::RParen)) {
    if (Parser.parseExpression(E, EndLoc) ||
        check(!isa<X86MCExpr>(E), BaseLoc, "expected register here"))
      return true;

    // Check the register.
    BaseReg = cast<X86MCExpr>(E)->getReg();
    if (BaseReg == X86::EIZ || BaseReg == X86::RIZ)
      return Error(BaseLoc, "eiz and riz can only be used as index registers",
                   SMRange(BaseLoc, EndLoc));
  }

  if (parseOptionalToken(AsmToken::Comma)) {
    // Following the comma we should have either an index register, or a scale
    // value. We don't support the later form, but we want to parse it
    // correctly.
    //
    // Even though it would be completely consistent to support syntax like
    // "1(%eax,,1)", the assembler doesn't. Use "eiz" or "riz" for this.
    if (getLexer().isNot(AsmToken::RParen)) {
      if (Parser.parseTokenLoc(Loc) || Parser.parseExpression(E, EndLoc))
        return true;

      if (!isa<X86MCExpr>(E)) {
        // We've parsed an unexpected Scale Value instead of an index
        // register. Interpret it as an absolute.
        int64_t ScaleVal;
        if (!E->evaluateAsAbsolute(ScaleVal, getStreamer().getAssemblerPtr()))
          return Error(Loc, "expected absolute expression");
        if (ScaleVal != 1)
          Warning(Loc, "scale factor without index register is ignored");
        Scale = 1;
      } else { // IndexReg Found.
        IndexReg = cast<X86MCExpr>(E)->getReg();

        if (BaseReg == X86::RIP)
          return Error(Loc,
                       "%rip as base register can not have an index register");
        if (IndexReg == X86::RIP)
          return Error(Loc, "%rip is not allowed as an index register");

        if (parseOptionalToken(AsmToken::Comma)) {
          // Parse the scale amount:
          //  ::= ',' [scale-expression]

          // A scale amount without an index is ignored.
          if (getLexer().isNot(AsmToken::RParen)) {
            int64_t ScaleVal;
            if (Parser.parseTokenLoc(Loc) ||
                Parser.parseAbsoluteExpression(ScaleVal))
              return Error(Loc, "expected scale expression");
            Scale = (unsigned)ScaleVal;
            // Validate the scale amount.
            if (getX86MCRegisterClass(X86::GR16RegClassID).contains(BaseReg) &&
                Scale != 1)
              return Error(Loc, "scale factor in 16-bit address must be 1");
            if (checkScale(Scale, ErrMsg))
              return Error(Loc, ErrMsg);
          }
        }
      }
    }
  }

  // Ok, we've eaten the memory operand, verify we have a ')' and eat it too.
  if (parseToken(AsmToken::RParen, "unexpected token in memory operand"))
    return true;

  // This is to support otherwise illegal operand (%dx) found in various
  // unofficial manuals examples (e.g. "out[s]?[bwl]? %al, (%dx)") and must now
  // be supported. Mark such DX variants separately fix only in special cases.
  if (BaseReg == X86::DX && !IndexReg && Scale == 1 && !SegReg &&
      isa<MCConstantExpr>(Disp) &&
      cast<MCConstantExpr>(Disp)->getValue() == 0) {
    Operands.push_back(X86Operand::CreateDXReg(BaseLoc, BaseLoc));
    return false;
  }

  if (CheckBaseRegAndIndexRegAndScale(BaseReg, IndexReg, Scale, is64BitMode(),
                                      ErrMsg))
    return Error(BaseLoc, ErrMsg);

  if (CheckDispOverflow(BaseReg, IndexReg, Disp, BaseLoc))
    return true;

  if (SegReg || BaseReg || IndexReg)
    Operands.push_back(X86Operand::CreateMem(getPointerWidth(), SegReg, Disp,
                                             BaseReg, IndexReg, Scale, StartLoc,
                                             EndLoc));
  else
    Operands.push_back(
        X86Operand::CreateMem(getPointerWidth(), Disp, StartLoc, EndLoc));
  return false;
}

// Parse either a standard primary expression or a register.
bool X86AsmParser::parsePrimaryExpr(const MCExpr *&Res, SMLoc &EndLoc) {
  MCAsmParser &Parser = getParser();
  // See if this is a register first.
  if (getTok().is(AsmToken::Percent) ||
      (isParsingIntelSyntax() && getTok().is(AsmToken::Identifier) &&
       MatchRegisterName(Parser.getTok().getString()))) {
    SMLoc StartLoc = Parser.getTok().getLoc();
    MCRegister RegNo;
    if (parseRegister(RegNo, StartLoc, EndLoc))
      return true;
    Res = X86MCExpr::create(RegNo, Parser.getContext());
    return false;
  }
  return Parser.parsePrimaryExpr(Res, EndLoc, nullptr);
}

bool X86AsmParser::parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                                    SMLoc NameLoc, OperandVector &Operands) {
  MCAsmParser &Parser = getParser();
  InstInfo = &Info;

  MasmXlatSeg = MCRegister();
  MasmXlatAdSize = false;
  MasmLabelImm = StringRef();
  MasmFwdLabelMov = false;
  MasmNearBranch = false;
  MasmPushSize = 0;
  MasmLock = false;
  MasmBroadcast = false;
  MasmOperandIndex = 0;
  MasmMnemonic = Name.lower();
  // (llvm-ml's generated prologue: {load} mov ebp, esp.)
  if (Parser.isParsingMasm() && Name != "{") {
    const std::string Lower = Name.lower();
    // ML.EXE: a name that is no instruction, then a register or PTR: a
    // syntax error at that word.
    if (getTok().is(AsmToken::Identifier) &&
        !StringSwitch<bool>(Lower)
             .Cases({"pushd", "popd", "pushw", "popw", "pushq", "popq"}, true)
             .Cases({"retn", "retf", "retd", "retw", "xlat"}, true)
             .Default(false) &&
        !isMasmCompareName(Lower) &&
        !X86CheckMnemonic(Lower, getAvailableFeatures(), 1) &&
        !X86CheckMnemonic(Lower, getAvailableFeatures(), 0)) {
      MCRegister Reg;
      SMLoc RS, RE;
      const AsmToken Next = getTok();
      if (Next.getString().equals_insensitive("ptr") ||
          MatchRegisterName(Next.getString().lower())) {
        (void)Reg;
        (void)RS;
        (void)RE;
        return Error(Next.getLoc(),
                     "A2008:syntax error : " + Next.getString());
      }
      // (Else at the name itself, before a name that is no type or symbol.)
      AsmTypeInfo Type;
      if (Parser.lookUpType(Next.getString(), Type) &&
          !getContext().lookupSymbol(Next.getString()))
        return Error(NameLoc, "A2008:syntax error : " + Name);
    }
    // ML64.EXE knows PUSHW only, ML.EXE PUSHW and PUSHD; RETN is 32-bit.
    if ((is64BitMode() &&
         StringSwitch<bool>(Lower)
             .Cases({"pushd", "pushq", "retn", "pushfd", "popfd"}, true)
             .Cases({"aaa", "aad", "aam", "aas", "daa", "das"}, true)
             .Cases({"into", "salc"}, true)
             .Default(false)) ||
        (!is64BitMode() && (Lower == "popd" || Lower == "popw")))
      return Error(NameLoc, "A2008:syntax error : " + Name);
    if (Lower == "pushw" || Lower == "pushd") {
      MasmPushSize = Lower == "pushw" ? 16 : 32;
      Name = "push";
    }
  }

  // Reset the forced VEX encoding.
  ForcedOpcodePrefix = OpcodePrefix_Default;
  ForcedDispEncoding = DispEncoding_Default;
  ForcedOpcodeForm = OpcodeForm_Default;
  UseApxExtendedReg = false;
  ForcedNoFlag = false;

  // Parse pseudo prefixes.
  while (true) {
    if (Name == "{") {
      if (getLexer().isNot(AsmToken::Identifier))
        return Error(Parser.getTok().getLoc(), "Unexpected token after '{'");
      std::string Prefix = Parser.getTok().getString().lower();
      Parser.Lex(); // Eat identifier.
      if (getLexer().isNot(AsmToken::RCurly))
        return Error(Parser.getTok().getLoc(), "Expected '}'");
      Parser.Lex(); // Eat curly.

      if (Prefix == "rex")
        ForcedOpcodePrefix = OpcodePrefix_REX;
      else if (Prefix == "rex2")
        ForcedOpcodePrefix = OpcodePrefix_REX2;
      else if (Prefix == "vex")
        ForcedOpcodePrefix = OpcodePrefix_VEX;
      else if (Prefix == "vex2")
        ForcedOpcodePrefix = OpcodePrefix_VEX2;
      else if (Prefix == "vex3")
        ForcedOpcodePrefix = OpcodePrefix_VEX3;
      else if (Prefix == "evex")
        ForcedOpcodePrefix = OpcodePrefix_EVEX;
      else if (Prefix == "disp8")
        ForcedDispEncoding = DispEncoding_Disp8;
      else if (Prefix == "disp32")
        ForcedDispEncoding = DispEncoding_Disp32;
      else if (Prefix == "load")
        ForcedOpcodeForm = OpcodeForm_Load;
      else if (Prefix == "store")
        ForcedOpcodeForm = OpcodeForm_Store;
      else if (Prefix == "nf")
        ForcedNoFlag = true;
      else
        return Error(NameLoc, "unknown prefix");

      NameLoc = Parser.getTok().getLoc();
      if (getLexer().is(AsmToken::LCurly)) {
        Parser.Lex();
        Name = "{";
      } else {
        if (getLexer().isNot(AsmToken::Identifier))
          return Error(Parser.getTok().getLoc(), "Expected identifier");
        // FIXME: The mnemonic won't match correctly if its not in lower case.
        Name = Parser.getTok().getString();
        Parser.Lex();
      }
      continue;
    }
    // Parse MASM style pseudo prefixes.
    if (isParsingMSInlineAsm()) {
      if (Name.equals_insensitive("vex"))
        ForcedOpcodePrefix = OpcodePrefix_VEX;
      else if (Name.equals_insensitive("vex2"))
        ForcedOpcodePrefix = OpcodePrefix_VEX2;
      else if (Name.equals_insensitive("vex3"))
        ForcedOpcodePrefix = OpcodePrefix_VEX3;
      else if (Name.equals_insensitive("evex"))
        ForcedOpcodePrefix = OpcodePrefix_EVEX;

      if (ForcedOpcodePrefix != OpcodePrefix_Default) {
        if (getLexer().isNot(AsmToken::Identifier))
          return Error(Parser.getTok().getLoc(), "Expected identifier");
        // FIXME: The mnemonic won't match correctly if its not in lower case.
        Name = Parser.getTok().getString();
        NameLoc = Parser.getTok().getLoc();
        Parser.Lex();
      }
    }
    break;
  }
  MasmMnemonic = Name.lower();

  // Support the suffix syntax for overriding displacement size as well.
  if (Name.consume_back(".d32")) {
    ForcedDispEncoding = DispEncoding_Disp32;
  } else if (Name.consume_back(".d8")) {
    ForcedDispEncoding = DispEncoding_Disp8;
  }

  StringRef PatchedName = Name;

  // Hack to skip "short" following Jcc.
  if (isParsingIntelSyntax() &&
      (PatchedName == "jmp" || PatchedName == "jc" || PatchedName == "jnc" ||
       PatchedName == "jcxz" || PatchedName == "jecxz" ||
       (PatchedName.starts_with("j") &&
        ParseConditionCode(PatchedName.substr(1)) != X86::COND_INVALID))) {
    StringRef NextTok = Parser.getTok().getString();
    if (Parser.isParsingMasm() ? NextTok.equals_insensitive("short")
                               : NextTok == "short") {
      SMLoc NameEndLoc =
          NameLoc.getFromPointer(NameLoc.getPointer() + Name.size());
      // Eat the short keyword.
      Parser.Lex();
      // MS and GAS ignore the short keyword; they both determine the jmp type
      // based on the distance of the label. (NASM does emit different code with
      // and without "short," though.)
      InstInfo->AsmRewrites->emplace_back(AOK_Skip, NameEndLoc,
                                          NextTok.size() + 1);
    }
  }

  // FIXME: Hack to recognize setneb as setne.
  if (PatchedName.starts_with("set") && PatchedName.ends_with("b") &&
      PatchedName != "setzub" && PatchedName != "setzunb" &&
      PatchedName != "setb" && PatchedName != "setnb")
    PatchedName = PatchedName.substr(0, Name.size()-1);

  unsigned ComparisonPredicate = ~0U;

  // FIXME: Hack to recognize cmp<comparison code>{sh,ss,sd,ph,ps,pd}.
  if ((PatchedName.starts_with("cmp") || PatchedName.starts_with("vcmp")) &&
      (PatchedName.ends_with("ss") || PatchedName.ends_with("sd") ||
       PatchedName.ends_with("sh") || PatchedName.ends_with("ph") ||
       PatchedName.ends_with("bf16") || PatchedName.ends_with("ps") ||
       PatchedName.ends_with("pd"))) {
    bool IsVCMP = PatchedName[0] == 'v';
    unsigned CCIdx = IsVCMP ? 4 : 3;
    unsigned suffixLength = PatchedName.ends_with("bf16") ? 5 : 2;
    unsigned CC = StringSwitch<unsigned>(
      PatchedName.slice(CCIdx, PatchedName.size() - suffixLength))
      .Case("eq",       0x00)
      .Case("eq_oq",    0x00)
      .Case("lt",       0x01)
      .Case("lt_os",    0x01)
      .Case("le",       0x02)
      .Case("le_os",    0x02)
      .Case("unord",    0x03)
      .Case("unord_q",  0x03)
      .Case("neq",      0x04)
      .Case("neq_uq",   0x04)
      .Case("nlt",      0x05)
      .Case("nlt_us",   0x05)
      .Case("nle",      0x06)
      .Case("nle_us",   0x06)
      .Case("ord",      0x07)
      .Case("ord_q",    0x07)
      /* AVX only from here */
      .Case("eq_uq",    0x08)
      .Case("nge",      0x09)
      .Case("nge_us",   0x09)
      .Case("ngt",      0x0A)
      .Case("ngt_us",   0x0A)
      .Case("false",    0x0B)
      .Case("false_oq", 0x0B)
      .Case("neq_oq",   0x0C)
      .Case("ge",       0x0D)
      .Case("ge_os",    0x0D)
      .Case("gt",       0x0E)
      .Case("gt_os",    0x0E)
      .Case("true",     0x0F)
      .Case("true_uq",  0x0F)
      .Case("eq_os",    0x10)
      .Case("lt_oq",    0x11)
      .Case("le_oq",    0x12)
      .Case("unord_s",  0x13)
      .Case("neq_us",   0x14)
      .Case("nlt_uq",   0x15)
      .Case("nle_uq",   0x16)
      .Case("ord_s",    0x17)
      .Case("eq_us",    0x18)
      .Case("nge_uq",   0x19)
      .Case("ngt_uq",   0x1A)
      .Case("false_os", 0x1B)
      .Case("neq_os",   0x1C)
      .Case("ge_oq",    0x1D)
      .Case("gt_oq",    0x1E)
      .Case("true_us",  0x1F)
      .Default(~0U);
    if (CC != ~0U && (IsVCMP || CC < 8) &&
        (IsVCMP || PatchedName.back() != 'h')) {
      if (PatchedName.ends_with("ss"))
        PatchedName = IsVCMP ? "vcmpss" : "cmpss";
      else if (PatchedName.ends_with("sd"))
        PatchedName = IsVCMP ? "vcmpsd" : "cmpsd";
      else if (PatchedName.ends_with("ps"))
        PatchedName = IsVCMP ? "vcmpps" : "cmpps";
      else if (PatchedName.ends_with("pd"))
        PatchedName = IsVCMP ? "vcmppd" : "cmppd";
      else if (PatchedName.ends_with("sh"))
        PatchedName = "vcmpsh";
      else if (PatchedName.ends_with("ph"))
        PatchedName = "vcmpph";
      else if (PatchedName.ends_with("bf16"))
        PatchedName = "vcmpbf16";
      else
        llvm_unreachable("Unexpected suffix!");

      ComparisonPredicate = CC;
    }
  }

  // FIXME: Hack to recognize vpcmp<comparison code>{ub,uw,ud,uq,b,w,d,q}.
  if (PatchedName.starts_with("vpcmp") &&
      (PatchedName.back() == 'b' || PatchedName.back() == 'w' ||
       PatchedName.back() == 'd' || PatchedName.back() == 'q')) {
    unsigned SuffixSize = PatchedName.drop_back().back() == 'u' ? 2 : 1;
    unsigned CC = StringSwitch<unsigned>(
      PatchedName.slice(5, PatchedName.size() - SuffixSize))
      .Case("eq",    0x0) // Only allowed on unsigned. Checked below.
      .Case("lt",    0x1)
      .Case("le",    0x2)
      //.Case("false", 0x3) // Not a documented alias.
      .Case("neq",   0x4)
      .Case("nlt",   0x5)
      .Case("nle",   0x6)
      //.Case("true",  0x7) // Not a documented alias.
      .Default(~0U);
    if (CC != ~0U && (CC != 0 || SuffixSize == 2)) {
      switch (PatchedName.back()) {
      default: llvm_unreachable("Unexpected character!");
      case 'b': PatchedName = SuffixSize == 2 ? "vpcmpub" : "vpcmpb"; break;
      case 'w': PatchedName = SuffixSize == 2 ? "vpcmpuw" : "vpcmpw"; break;
      case 'd': PatchedName = SuffixSize == 2 ? "vpcmpud" : "vpcmpd"; break;
      case 'q': PatchedName = SuffixSize == 2 ? "vpcmpuq" : "vpcmpq"; break;
      }
      // Set up the immediate to push into the operands later.
      ComparisonPredicate = CC;
    }
  }

  // FIXME: Hack to recognize vpcom<comparison code>{ub,uw,ud,uq,b,w,d,q}.
  if (PatchedName.starts_with("vpcom") &&
      (PatchedName.back() == 'b' || PatchedName.back() == 'w' ||
       PatchedName.back() == 'd' || PatchedName.back() == 'q')) {
    unsigned SuffixSize = PatchedName.drop_back().back() == 'u' ? 2 : 1;
    unsigned CC = StringSwitch<unsigned>(
      PatchedName.slice(5, PatchedName.size() - SuffixSize))
      .Case("lt",    0x0)
      .Case("le",    0x1)
      .Case("gt",    0x2)
      .Case("ge",    0x3)
      .Case("eq",    0x4)
      .Case("neq",   0x5)
      .Case("false", 0x6)
      .Case("true",  0x7)
      .Default(~0U);
    if (CC != ~0U) {
      switch (PatchedName.back()) {
      default: llvm_unreachable("Unexpected character!");
      case 'b': PatchedName = SuffixSize == 2 ? "vpcomub" : "vpcomb"; break;
      case 'w': PatchedName = SuffixSize == 2 ? "vpcomuw" : "vpcomw"; break;
      case 'd': PatchedName = SuffixSize == 2 ? "vpcomud" : "vpcomd"; break;
      case 'q': PatchedName = SuffixSize == 2 ? "vpcomuq" : "vpcomq"; break;
      }
      // Set up the immediate to push into the operands later.
      ComparisonPredicate = CC;
    }
  }

  // Determine whether this is an instruction prefix.
  // FIXME:
  // Enhance prefixes integrity robustness. for example, following forms
  // are currently tolerated:
  // repz repnz <insn>    ; GAS errors for the use of two similar prefixes
  // lock addq %rax, %rbx ; Destination operand must be of memory type
  // xacquire <insn>      ; xacquire must be accompanied by 'lock'
  bool IsPrefix =
      StringSwitch<bool>(Name)
          .Cases({"cs", "ds", "es", "fs", "gs", "ss"}, true)
          .Cases({"rex64", "data32", "data16", "addr32", "addr16"}, true)
          .Cases({"xacquire", "xrelease"}, true)
          .Cases({"acquire", "release"}, isParsingIntelSyntax())
          .Default(false);

  auto isLockRepeatNtPrefix = [](StringRef N) {
    return StringSwitch<bool>(N)
        .Cases({"lock", "rep", "repe", "repz", "repne", "repnz", "notrack"},
               true)
        .Default(false);
  };

  bool CurlyAsEndOfStatement = false;

  unsigned Flags = X86::IP_NO_PREFIX;
  std::string MasmPrefix;
  const SMLoc PrefixLoc = NameLoc;
  while (isLockRepeatNtPrefix(Name.lower())) {
    if (Parser.isParsingMasm() && Name != "notrack") {
      // ML.EXE: one prefix, and an instruction on its line.
      const AsmToken &Next = getTok();
      if (!MasmPrefix.empty() && Next.isNot(AsmToken::EndOfStatement))
        return Error(Next.getLoc(), "A2008:syntax error : " + Next.getString());
      MasmPrefix = Name.lower();
      if (Next.isNot(AsmToken::Identifier))
        return Error(PrefixLoc, "A2008:syntax error : " + MasmPrefix);
    }
    unsigned Prefix =
        StringSwitch<unsigned>(Name)
            .Case("lock", X86::IP_HAS_LOCK)
            .Cases({"rep", "repe", "repz"}, X86::IP_HAS_REPEAT)
            .Cases({"repne", "repnz"}, X86::IP_HAS_REPEAT_NE)
            .Case("notrack", X86::IP_HAS_NOTRACK)
            .Default(X86::IP_NO_PREFIX); // Invalid prefix (impossible)
    Flags |= Prefix;
    if (getLexer().is(AsmToken::EndOfStatement)) {
      // We don't have real instr with the given prefix
      //  let's use the prefix as the instr.
      // TODO: there could be several prefixes one after another
      Flags = X86::IP_NO_PREFIX;
      break;
    }
    // FIXME: The mnemonic won't match correctly if its not in lower case.
    Name = Parser.getTok().getString();
    if (Parser.isParsingMasm()) {
      MasmMnemonic = Name.lower();
      Name = MasmMnemonic;
    }
    Parser.Lex(); // eat the prefix
    // Hack: we could have something like "rep # some comment" or
    //    "lock; cmpxchg16b $1" or "lock\0A\09incl" or "lock/incl"
    while (Name.starts_with(";") || Name.starts_with("\n") ||
           Name.starts_with("#") || Name.starts_with("\t") ||
           Name.starts_with("/")) {
      // FIXME: The mnemonic won't match correctly if its not in lower case.
      Name = Parser.getTok().getString();
      Parser.Lex(); // go to next prefix or instr
    }
  }

  if (Flags)
    PatchedName = Name;

  // ML.EXE: LOCK or REP is of some instructions only.
  if (!MasmPrefix.empty() && !takesMasmPrefix(MasmPrefix, Name)) {
    if (MatchRegisterName(Name))
      return Error(PrefixLoc, "A2008:syntax error : " + Name);
    if (Name != "retn" && !isMasmCompareName(Name) &&
        !X86CheckMnemonic(Name, getAvailableFeatures(), 1) &&
        !X86CheckMnemonic(Name, getAvailableFeatures(), 0))
      return Error(PrefixLoc, "A2008:syntax error : " + MasmPrefix);
    return Error(NameLoc, "A2068:instruction prefix not allowed");
  }
  MasmLock = MasmPrefix == "lock";

  // Hacks to handle 'data16' and 'data32'
  if (PatchedName == "data16" && is16BitMode()) {
    return Error(NameLoc, "redundant data16 prefix");
  }
  if (PatchedName == "data32") {
    if (is32BitMode())
      return Error(NameLoc, "redundant data32 prefix");
    if (is64BitMode())
      return Error(NameLoc, "'data32' is not supported in 64-bit mode");
    // Hack to 'data16' for the table lookup.
    PatchedName = "data16";

    if (getLexer().isNot(AsmToken::EndOfStatement)) {
      StringRef Next = Parser.getTok().getString();
      getLexer().Lex();
      // data32 effectively changes the instruction suffix.
      // TODO Generalize.
      if (Next == "callw")
        Next = "calll";
      if (Next == "ljmpw")
        Next = "ljmpl";

      Name = Next;
      PatchedName = Name;
      ForcedDataPrefix = X86::Is32Bit;
      IsPrefix = false;
    }
  }

  Operands.push_back(X86Operand::CreateToken(PatchedName, NameLoc));

  // Push the immediate if we extracted one from the mnemonic.
  if (ComparisonPredicate != ~0U && !isParsingIntelSyntax()) {
    const MCExpr *ImmOp = MCConstantExpr::create(ComparisonPredicate,
                                                 getParser().getContext());
    Operands.push_back(X86Operand::CreateImm(ImmOp, NameLoc, NameLoc));
  }

  // Parse condtional flags after mnemonic.
  if ((Name.starts_with("ccmp") || Name.starts_with("ctest")) &&
      parseCFlagsOp(Operands))
    return true;

  // This does the actual operand parsing.  Don't parse any more if we have a
  // prefix juxtaposed with an operation like "lock incl 4(%rax)", because we
  // just want to parse the "lock" as the first instruction and the "incl" as
  // the next one.
  if (getLexer().isNot(AsmToken::EndOfStatement) && !IsPrefix) {
    if (Parser.isParsingMasm() && isMasmNoOperandName(Name)) {
      const AsmToken &First = getTok();
      return Error(First.getLoc(),
                   "A2008:syntax error : " + (First.is(AsmToken::Integer)
                                                  ? StringRef("integer")
                                                  : First.getString()));
    }
    // Parse '*' modifier.
    if (getLexer().is(AsmToken::Star))
      Operands.push_back(X86Operand::CreateToken("*", consumeToken()));

    // Read the operands.
    while (true) {
      ++MasmOperandIndex;
      if (parseOperand(Operands, Name))
        return true;
      if (HandleAVX512Operand(Operands))
        return true;

      // check for comma and eat it
      if (getLexer().isNot(AsmToken::Comma))
        break;
      const SMLoc CommaLoc = getTok().getLoc();
      Parser.Lex();
      if (Parser.isParsingMasm() && getLexer().is(AsmToken::EndOfStatement))
        return Error(CommaLoc, "A2008:syntax error : ,");
     }

    // In MS inline asm curly braces mark the beginning/end of a block,
    // therefore they should be interepreted as end of statement
    CurlyAsEndOfStatement =
        isParsingIntelSyntax() && isParsingMSInlineAsm() &&
        (getLexer().is(AsmToken::LCurly) || getLexer().is(AsmToken::RCurly));
    if (getLexer().isNot(AsmToken::EndOfStatement) && !CurlyAsEndOfStatement) {
      if (Parser.isParsingMasm()) {
        // ML.EXE: a parenthesis that is not open; an operator after a
        // register outside brackets.
        if (getLexer().is(AsmToken::RParen) || getLexer().is(AsmToken::RBrac))
          return TokError("A2208:missing left parenthesis in expression");
        if (Operands.size() > 1 &&
            static_cast<X86Operand &>(*Operands.back()).isReg()) {
          if (getLexer().is(AsmToken::Plus) || getLexer().is(AsmToken::Minus))
            return TokError("A2032:invalid use of register");
          if (getLexer().is(AsmToken::Star) || getLexer().is(AsmToken::Slash))
            return TokError("A2026:constant expected");
        }
      }
      return TokError("unexpected token in argument list");
    }
  }

  // Push the immediate if we extracted one from the mnemonic.
  if (ComparisonPredicate != ~0U && isParsingIntelSyntax()) {
    const MCExpr *ImmOp = MCConstantExpr::create(ComparisonPredicate,
                                                 getParser().getContext());
    Operands.push_back(X86Operand::CreateImm(ImmOp, NameLoc, NameLoc));
  }

  // Consume the EndOfStatement or the prefix separator Slash
  if (getLexer().is(AsmToken::EndOfStatement) ||
      (IsPrefix && getLexer().is(AsmToken::Slash)))
    Parser.Lex();
  else if (CurlyAsEndOfStatement)
    // Add an actual EndOfStatement before the curly brace
    Info.AsmRewrites->emplace_back(AOK_EndOfStatement,
                                   getLexer().getTok().getLoc(), 0);

  // This is for gas compatibility and cannot be done in td.
  // Adding "p" for some floating point with no argument.
  // For example: fsub --> fsubp
  bool IsFp =
    Name == "fsub" || Name == "fdiv" || Name == "fsubr" || Name == "fdivr";
  if (IsFp && Operands.size() == 1) {
    const char *Repl = StringSwitch<const char *>(Name)
      .Case("fsub", "fsubp")
      .Case("fdiv", "fdivp")
      .Case("fsubr", "fsubrp")
      .Case("fdivr", "fdivrp");
    static_cast<X86Operand &>(*Operands[0]).setTokenValue(Repl);
  }

  // (ML64.EXE encodes 'mov ax, ds' with 66 8c; the operands are Intel-order.)
  if ((Name == "mov" || Name == "movw" || Name == "movl") &&
      (Operands.size() == 3) && !getTargetOptions().X86MasmEncoding) {
    X86Operand &Op1 = (X86Operand &)*Operands[1];
    X86Operand &Op2 = (X86Operand &)*Operands[2];
    SMLoc Loc = Op1.getEndLoc();
    // Moving a 32 or 16 bit value into a segment register has the same
    // behavior. Modify such instructions to always take shorter form.
    if (Op1.isReg() && Op2.isReg() &&
        getX86MCRegisterClass(X86::SEGMENT_REGRegClassID)
            .contains(Op2.getReg()) &&
        (getX86MCRegisterClass(X86::GR16RegClassID).contains(Op1.getReg()) ||
         getX86MCRegisterClass(X86::GR32RegClassID).contains(Op1.getReg()))) {
      // Change instruction name to match new instruction.
      if (Name != "mov" && Name[3] == (is16BitMode() ? 'l' : 'w')) {
        Name = is16BitMode() ? "movw" : "movl";
        Operands[0] = X86Operand::CreateToken(Name, NameLoc);
      }
      // Select the correct equivalent 16-/32-bit source register.
      MCRegister Reg =
          getX86SubSuperRegister(Op1.getReg(), is16BitMode() ? 16 : 32);
      Operands[1] = X86Operand::CreateReg(Reg, Loc, Loc);
    }
  }

  // This is a terrible hack to handle "out[s]?[bwl]? %al, (%dx)" ->
  // "outb %al, %dx".  Out doesn't take a memory form, but this is a widely
  // documented form in various unofficial manuals, so a lot of code uses it.
  if ((Name == "outb" || Name == "outsb" || Name == "outw" || Name == "outsw" ||
       Name == "outl" || Name == "outsl" || Name == "out" || Name == "outs") &&
      Operands.size() == 3) {
    X86Operand &Op = (X86Operand &)*Operands.back();
    if (Op.isDXReg())
      Operands.back() = X86Operand::CreateReg(X86::DX, Op.getStartLoc(),
                                              Op.getEndLoc());
  }
  // Same hack for "in[s]?[bwl]? (%dx), %al" -> "inb %dx, %al".
  if ((Name == "inb" || Name == "insb" || Name == "inw" || Name == "insw" ||
       Name == "inl" || Name == "insl" || Name == "in" || Name == "ins") &&
      Operands.size() == 3) {
    X86Operand &Op = (X86Operand &)*Operands[1];
    if (Op.isDXReg())
      Operands[1] = X86Operand::CreateReg(X86::DX, Op.getStartLoc(),
                                          Op.getEndLoc());
  }

  SmallVector<std::unique_ptr<MCParsedAsmOperand>, 2> TmpOperands;
  bool HadVerifyError = false;

  // Append default arguments to "ins[bwld]"
  if (Name.starts_with("ins") &&
      (Operands.size() == 1 || Operands.size() == 3) &&
      (Name == "insb" || Name == "insw" || Name == "insl" || Name == "insd" ||
       Name == "ins")) {

    AddDefaultSrcDestOperands(TmpOperands,
                              X86Operand::CreateReg(X86::DX, NameLoc, NameLoc),
                              DefaultMemDIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Append default arguments to "outs[bwld]"
  if (Name.starts_with("outs") &&
      (Operands.size() == 1 || Operands.size() == 3) &&
      (Name == "outsb" || Name == "outsw" || Name == "outsl" ||
       Name == "outsd" || Name == "outs")) {
    AddDefaultSrcDestOperands(TmpOperands, DefaultMemSIOperand(NameLoc),
                              X86Operand::CreateReg(X86::DX, NameLoc, NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Transform "lods[bwlq]" into "lods[bwlq] ($SIREG)" for appropriate
  // values of $SIREG according to the mode. It would be nice if this
  // could be achieved with InstAlias in the tables.
  if (Name.starts_with("lods") &&
      (Operands.size() == 1 || Operands.size() == 2) &&
      (Name == "lods" || Name == "lodsb" || Name == "lodsw" ||
       Name == "lodsl" || Name == "lodsd" || Name == "lodsq")) {
    TmpOperands.push_back(DefaultMemSIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Transform "stos[bwlq]" into "stos[bwlq] ($DIREG)" for appropriate
  // values of $DIREG according to the mode. It would be nice if this
  // could be achieved with InstAlias in the tables.
  if (Name.starts_with("stos") &&
      (Operands.size() == 1 || Operands.size() == 2) &&
      (Name == "stos" || Name == "stosb" || Name == "stosw" ||
       Name == "stosl" || Name == "stosd" || Name == "stosq")) {
    TmpOperands.push_back(DefaultMemDIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Transform "scas[bwlq]" into "scas[bwlq] ($DIREG)" for appropriate
  // values of $DIREG according to the mode. It would be nice if this
  // could be achieved with InstAlias in the tables.
  if (Name.starts_with("scas") &&
      (Operands.size() == 1 || Operands.size() == 2) &&
      (Name == "scas" || Name == "scasb" || Name == "scasw" ||
       Name == "scasl" || Name == "scasd" || Name == "scasq")) {
    TmpOperands.push_back(DefaultMemDIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Add default SI and DI operands to "cmps[bwlq]".
  if (Name.starts_with("cmps") &&
      (Operands.size() == 1 || Operands.size() == 3) &&
      (Name == "cmps" || Name == "cmpsb" || Name == "cmpsw" ||
       Name == "cmpsl" || Name == "cmpsd" || Name == "cmpsq")) {
    AddDefaultSrcDestOperands(TmpOperands, DefaultMemDIOperand(NameLoc),
                              DefaultMemSIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Add default SI and DI operands to "movs[bwlq]".
  if (((Name.starts_with("movs") &&
        (Name == "movs" || Name == "movsb" || Name == "movsw" ||
         Name == "movsl" || Name == "movsd" || Name == "movsq")) ||
       (Name.starts_with("smov") &&
        (Name == "smov" || Name == "smovb" || Name == "smovw" ||
         Name == "smovl" || Name == "smovd" || Name == "smovq"))) &&
      (Operands.size() == 1 || Operands.size() == 3)) {
    if (Name == "movsd" && Operands.size() == 1 && !isParsingIntelSyntax())
      Operands.back() = X86Operand::CreateToken("movsl", NameLoc);
    AddDefaultSrcDestOperands(TmpOperands, DefaultMemSIOperand(NameLoc),
                              DefaultMemDIOperand(NameLoc));
    HadVerifyError = VerifyAndAdjustOperands(Operands, TmpOperands);
  }

  // Check if we encountered an error for one the string insturctions
  if (HadVerifyError) {
    return HadVerifyError;
  }

  // Transforms "xlat mem8" into "xlatb"
  if ((Name == "xlat" || Name == "xlatb") && Operands.size() == 2) {
    X86Operand &Op1 = static_cast<X86Operand &>(*Operands[1]);
    if (Op1.isMem8()) {
      if (getTargetOptions().X86MasmEncoding) {
        MCRegister Base = Op1.getMemBaseReg();
        MasmXlatSeg = Op1.getMemSegReg() == X86::DS ? MCRegister()
                                                    : Op1.getMemSegReg();
        MasmXlatAdSize =
            Base && (is64BitMode()
                         ? getX86MCRegisterClass(X86::GR32RegClassID).contains(Base)
                     : is32BitMode()
                         ? getX86MCRegisterClass(X86::GR16RegClassID).contains(Base)
                         : getX86MCRegisterClass(X86::GR32RegClassID).contains(Base));
      }
      Warning(Op1.getStartLoc(), "memory operand is only for determining the "
                                 "size, (R|E)BX will be used for the location");
      Operands.pop_back();
      static_cast<X86Operand &>(*Operands[0]).setTokenValue("xlatb");
    }
  }

  if (Flags)
    Operands.push_back(X86Operand::CreatePrefix(Flags, NameLoc, NameLoc));
  return false;
}

static bool convertSSEToAVX(MCInst &Inst) {
  ArrayRef<X86TableEntry> Table{X86SSE2AVXTable};
  unsigned Opcode = Inst.getOpcode();
  const auto I = llvm::lower_bound(Table, Opcode);
  if (I == Table.end() || I->OldOpc != Opcode)
    return false;

  Inst.setOpcode(I->NewOpc);
  // AVX variant of BLENDVPD/BLENDVPS/PBLENDVB instructions has more
  // operand compare to SSE variant, which is added below
  if (X86::isBLENDVPD(Opcode) || X86::isBLENDVPS(Opcode) ||
      X86::isPBLENDVB(Opcode))
    Inst.addOperand(Inst.getOperand(2));

  return true;
}

/// The other ModRM-direction encoding of a reg,reg instruction: the
/// FOO / FOO_REV opcode pairs (ADD32rr = 01 /r, ADD32rr_REV = 03 /r; MOVAPSrr =
/// 0f 28 /r, MOVAPSrr_REV = 0f 29 /r). Both take the same MCInst operands, only
/// the reg and r/m fields trade places. 0 = no such pair.
static unsigned getReversedRegRegOpcode(const MCInstrInfo &MII,
                                        unsigned Opcode) {
  static const DenseMap<unsigned, unsigned> Pairs = [&MII] {
    StringMap<unsigned> ByName;
    for (unsigned I = 0, E = MII.getNumOpcodes(); I != E; ++I)
      ByName[MII.getName(I)] = I;
    DenseMap<unsigned, unsigned> M;
    for (const auto &KV : ByName) {
      StringRef Name = KV.getKey();
      if (!Name.consume_back("_REV"))
        continue;
      auto It = ByName.find(Name);
      if (It == ByName.end())
        continue;
      M[It->second] = KV.getValue();
      M[KV.getValue()] = It->second;
    }
    return M;
  }();
  return Pairs.lookup(Opcode);
}

/// {load}/{store}: switch to the requested ModRM direction when the
/// instruction has it; otherwise the default encoding stays (as in GNU as).
bool X86AsmParser::applyForcedOpcodeForm(MCInst &Inst) {
  auto Form = [&](unsigned Opc) {
    return MII.get(Opc).TSFlags & X86II::FormMask;
  };
  uint64_t Want = ForcedOpcodeForm == OpcodeForm_Load ? X86II::MRMSrcReg
                                                      : X86II::MRMDestReg;
  if (Form(Inst.getOpcode()) == Want)
    return false;
  unsigned Rev = getReversedRegRegOpcode(MII, Inst.getOpcode());
  if (!Rev || Form(Rev) != Want)
    return false;
  Inst.setOpcode(Rev);
  return true;
}

bool X86AsmParser::processInstruction(MCInst &Inst, const OperandVector &Ops) {
  if (getTargetOptions().X86Sse2Avx && convertSSEToAVX(Inst))
    return true;

  // {load}/{store} fix the ModRM direction: no VEX2 commutation/_REV swap.
  if (ForcedOpcodeForm != OpcodeForm_Default)
    return applyForcedOpcodeForm(Inst);

  // ML-MOV-RR: ML64.EXE encodes a MOV between registers with the r/m-first opcode (8B /r).
  if (getTargetOptions().X86MasmEncoding) {
    unsigned Rev;
    switch (Inst.getOpcode()) {
    case X86::MOV8rr:
    case X86::MOV16rr:
    case X86::MOV32rr:
    case X86::MOV64rr:
      Rev = getReversedRegRegOpcode(MII, Inst.getOpcode());
      assert(Rev && "no reversed register form of MOV");
      Inst.setOpcode(Rev);
      break;
    default:
      break;
    }
  }

  // ML64.EXE keeps the operand order (and a 3-byte VEX) as written.
  if (ForcedOpcodePrefix != OpcodePrefix_VEX3 &&
      !getTargetOptions().X86MasmEncoding &&
      X86::optimizeInstFromVEX3ToVEX2(Inst, MII.get(Inst.getOpcode())))
    return true;

  if (X86::optimizeShiftRotateWithImmediateOne(Inst))
    return true;

  auto replaceWithCCMPCTEST = [&](unsigned Opcode) -> bool {
    if (ForcedOpcodePrefix == OpcodePrefix_EVEX) {
      Inst.setFlags(~(X86::IP_USE_EVEX)&Inst.getFlags());
      Inst.setOpcode(Opcode);
      Inst.addOperand(MCOperand::createImm(0));
      Inst.addOperand(MCOperand::createImm(10));
      return true;
    }
    return false;
  };

  switch (Inst.getOpcode()) {
  default: return false;
  case X86::JMP_1:
    // {disp32} forces a larger displacement as if the instruction was relaxed.
    // NOTE: 16-bit mode uses 16-bit displacement even though it says {disp32}.
    // This matches GNU assembler.
    if (ForcedDispEncoding == DispEncoding_Disp32) {
      Inst.setOpcode(is16BitMode() ? X86::JMP_2 : X86::JMP_4);
      return true;
    }

    return false;
  case X86::JCC_1:
    // {disp32} forces a larger displacement as if the instruction was relaxed.
    // NOTE: 16-bit mode uses 16-bit displacement even though it says {disp32}.
    // This matches GNU assembler.
    if (ForcedDispEncoding == DispEncoding_Disp32) {
      Inst.setOpcode(is16BitMode() ? X86::JCC_2 : X86::JCC_4);
      return true;
    }

    return false;
  case X86::INT: {
    // Transforms "int $3" into "int3" as a size optimization.
    // We can't write this as an InstAlias.
    if (!Inst.getOperand(0).isImm() || Inst.getOperand(0).getImm() != 3)
      return false;
    Inst.clear();
    Inst.setOpcode(X86::INT3);
    return true;
  }
  // `{evex} cmp <>, <>` is alias of `ccmpt {dfv=} <>, <>`, and
  // `{evex} test <>, <>` is alias of `ctest {dfv=} <>, <>`
#define FROM_TO(FROM, TO)                                                      \
  case X86::FROM:                                                              \
    return replaceWithCCMPCTEST(X86::TO);
    FROM_TO(CMP64rr, CCMP64rr)
    FROM_TO(CMP64mi32, CCMP64mi32)
    FROM_TO(CMP64mi8, CCMP64mi8)
    FROM_TO(CMP64mr, CCMP64mr)
    FROM_TO(CMP64ri32, CCMP64ri32)
    FROM_TO(CMP64ri8, CCMP64ri8)
    FROM_TO(CMP64rm, CCMP64rm)

    FROM_TO(CMP32rr, CCMP32rr)
    FROM_TO(CMP32mi, CCMP32mi)
    FROM_TO(CMP32mi8, CCMP32mi8)
    FROM_TO(CMP32mr, CCMP32mr)
    FROM_TO(CMP32ri, CCMP32ri)
    FROM_TO(CMP32ri8, CCMP32ri8)
    FROM_TO(CMP32rm, CCMP32rm)

    FROM_TO(CMP16rr, CCMP16rr)
    FROM_TO(CMP16mi, CCMP16mi)
    FROM_TO(CMP16mi8, CCMP16mi8)
    FROM_TO(CMP16mr, CCMP16mr)
    FROM_TO(CMP16ri, CCMP16ri)
    FROM_TO(CMP16ri8, CCMP16ri8)
    FROM_TO(CMP16rm, CCMP16rm)

    FROM_TO(CMP8rr, CCMP8rr)
    FROM_TO(CMP8mi, CCMP8mi)
    FROM_TO(CMP8mr, CCMP8mr)
    FROM_TO(CMP8ri, CCMP8ri)
    FROM_TO(CMP8rm, CCMP8rm)

    FROM_TO(TEST64rr, CTEST64rr)
    FROM_TO(TEST64mi32, CTEST64mi32)
    FROM_TO(TEST64mr, CTEST64mr)
    FROM_TO(TEST64ri32, CTEST64ri32)

    FROM_TO(TEST32rr, CTEST32rr)
    FROM_TO(TEST32mi, CTEST32mi)
    FROM_TO(TEST32mr, CTEST32mr)
    FROM_TO(TEST32ri, CTEST32ri)

    FROM_TO(TEST16rr, CTEST16rr)
    FROM_TO(TEST16mi, CTEST16mi)
    FROM_TO(TEST16mr, CTEST16mr)
    FROM_TO(TEST16ri, CTEST16ri)

    FROM_TO(TEST8rr, CTEST8rr)
    FROM_TO(TEST8mi, CTEST8mi)
    FROM_TO(TEST8mr, CTEST8mr)
    FROM_TO(TEST8ri, CTEST8ri)
#undef FROM_TO
  }
}

/// MASM: an immediate that does not fit is an error. The matcher checks only
/// those that the CPU extends.
bool X86AsmParser::validateMasmImmediate(const MCInst &Inst,
                                         const OperandVector &Ops) {
  const uint64_t TSFlags = MII.get(Inst.getOpcode()).TSFlags;
  const unsigned Form = TSFlags & X86II::FormMask;
  if (!X86II::hasImm(TSFlags) || X86II::isImmPCRel(TSFlags) ||
      Form == X86II::RawFrmMemOffs || !Inst.getNumOperands())
    return false;
  const uint8_t BaseOpcode = X86II::getBaseOpcodeFor(TSFlags);
  const bool IsExtended =
      (TSFlags & X86II::OpMapMask) == X86II::OB &&
      (BaseOpcode == 0x83 || BaseOpcode == 0x6B || BaseOpcode == 0x6A);
  // (ENTER has two, the second one is a byte.)
  const MCOperand &Op = BaseOpcode == 0xC8 && Form == X86II::RawFrmImm8
                            ? Inst.getOperand(0)
                            : Inst.getOperand(Inst.getNumOperands() - 1);
  const unsigned Bits = 8 * X86II::getSizeOfImm(TSFlags);
  if (IsExtended || Bits == 64)
    return false;

  // A constant of EXTERN is no byte; for ML64.EXE, no word either (there is no
  // relocation for it). ENTER has a word and a byte.
  auto IsExternal = [&](const MCOperand &O) {
    if (!O.isExpr())
      return false;
    const MCExpr *Sym = O.getExpr();
    if (const auto *Sum = dyn_cast<MCBinaryExpr>(Sym))
      Sym = Sum->getLHS();
    const auto *Ref = dyn_cast<MCSymbolRefExpr>(Sym);
    if (!Ref)
      return false;
    const StringRef Name = Ref->getSymbol().getName();
    return getParser().isMasmExternalConstant(Name) ||
           (!is64BitMode() && Name.starts_with("_") &&
            getParser().isMasmExternalConstant(Name.drop_front()));
  };
  const bool IsEnter = BaseOpcode == 0xC8;
  if (((Bits == 8 || IsEnter || (Bits == 16 && is64BitMode())) &&
       IsExternal(Inst.getOperand(Inst.getNumOperands() - 1))) ||
      (IsEnter && is64BitMode() && IsExternal(Inst.getOperand(0))))
    return Error(Ops.back()->getStartLoc(),
                 is64BitMode() ? "A2024:invalid operand size for instruction"
                               : "A2004:symbol type conflict");

  // The range of the type, its negation, and negative numbers as unsigned ones
  // of 32 bits.
  const int64_t Value = Op.isImm() ? Op.getImm() : 0;
  const bool InRange =
      isUIntN(Bits, Value < 0 ? -uint64_t(Value) : uint64_t(Value)) ||
      (isUInt<32>(Value) && isIntN(Bits, int32_t(Value)));
  const bool IsWider = any_of(drop_begin(Ops), [&](const auto &Operand) {
    const auto &O = static_cast<const X86Operand &>(*Operand);
    return O.isImm() && O.Imm.MasmType * 8 > Bits;
  });
  // A typed value (LOW 0 + 100h) is cut to the operand, as in ML.EXE.
  const bool IsTyped = any_of(drop_begin(Ops), [&](const auto &Operand) {
    const auto &O = static_cast<const X86Operand &>(*Operand);
    return O.isImm() && O.Imm.MasmType;
  });
  if ((InRange || IsTyped) && !IsWider)
    return false;
  for (const auto &Operand : drop_begin(Ops))
    if (Operand->isImm()) {
      // (ENTER, RET and RETF.)
      const bool IsCount =
          BaseOpcode == 0xC8 || BaseOpcode == 0xC2 || BaseOpcode == 0xCA;
      if (Bits == 8)
        return Error(Operand->getStartLoc(),
                     "A2070:invalid instruction operands");
      if (Bits == 16)
        return Error(Operand->getStartLoc(),
                     IsCount
                         ? "A2024:invalid operand size for instruction"
                         : "A2022:instruction operands must be the same size");
      return Error(Operand->getStartLoc(),
                   "immediate operand does not fit in " + Twine(Bits) +
                       " bits");
    }
  return false;
}

bool X86AsmParser::validateInstruction(MCInst &Inst, const OperandVector &Ops) {
  using namespace X86;
  if (getParser().isParsingMasm() && validateMasmImmediate(Inst, Ops))
    return true;
  const MCRegisterInfo *MRI = getContext().getRegisterInfo();
  unsigned Opcode = Inst.getOpcode();
  uint64_t TSFlags = MII.get(Opcode).TSFlags;
  if (isVFCMADDCPH(Opcode) || isVFCMADDCSH(Opcode) || isVFMADDCPH(Opcode) ||
      isVFMADDCSH(Opcode)) {
    MCRegister Dest = Inst.getOperand(0).getReg();
    for (unsigned i = 2; i < Inst.getNumOperands(); i++)
      if (Inst.getOperand(i).isReg() && Dest == Inst.getOperand(i).getReg())
        return Warning(Ops[0]->getStartLoc(), "Destination register should be "
                                              "distinct from source registers");
  } else if (isVFCMULCPH(Opcode) || isVFCMULCSH(Opcode) || isVFMULCPH(Opcode) ||
             isVFMULCSH(Opcode)) {
    MCRegister Dest = Inst.getOperand(0).getReg();
    // The mask variants have different operand list. Scan from the third
    // operand to avoid emitting incorrect warning.
    //    VFMULCPHZrr   Dest, Src1, Src2
    //    VFMULCPHZrrk  Dest, Dest, Mask, Src1, Src2
    //    VFMULCPHZrrkz Dest, Mask, Src1, Src2
    for (unsigned i = ((TSFlags & X86II::EVEX_K) ? 2 : 1);
         i < Inst.getNumOperands(); i++)
      if (Inst.getOperand(i).isReg() && Dest == Inst.getOperand(i).getReg())
        return Warning(Ops[0]->getStartLoc(), "Destination register should be "
                                              "distinct from source registers");
  } else if (isV4FMADDPS(Opcode) || isV4FMADDSS(Opcode) ||
             isV4FNMADDPS(Opcode) || isV4FNMADDSS(Opcode) ||
             isVP4DPWSSDS(Opcode) || isVP4DPWSSD(Opcode)) {
    MCRegister Src2 =
        Inst.getOperand(Inst.getNumOperands() - X86::AddrNumOperands - 1)
            .getReg();
    unsigned Src2Enc = MRI->getEncodingValue(Src2);
    if (Src2Enc % 4 != 0) {
      StringRef RegName = X86IntelInstPrinter::getRegisterName(Src2);
      unsigned GroupStart = (Src2Enc / 4) * 4;
      unsigned GroupEnd = GroupStart + 3;
      return Warning(Ops[0]->getStartLoc(),
                     "source register '" + RegName + "' implicitly denotes '" +
                     RegName.take_front(3) + Twine(GroupStart) + "' to '" +
                     RegName.take_front(3) + Twine(GroupEnd) +
                     "' source group");
    }
  } else if (isVGATHERDPD(Opcode) || isVGATHERDPS(Opcode) ||
             isVGATHERQPD(Opcode) || isVGATHERQPS(Opcode) ||
             isVPGATHERDD(Opcode) || isVPGATHERDQ(Opcode) ||
             isVPGATHERQD(Opcode) || isVPGATHERQQ(Opcode)) {
    bool HasEVEX = (TSFlags & X86II::EncodingMask) == X86II::EVEX;
    if (HasEVEX) {
      unsigned Dest = MRI->getEncodingValue(Inst.getOperand(0).getReg());
      unsigned Index = MRI->getEncodingValue(
          Inst.getOperand(4 + X86::AddrIndexReg).getReg());
      if (Dest == Index)
        return Warning(Ops[0]->getStartLoc(), "index and destination registers "
                                              "should be distinct");
    } else {
      unsigned Dest = MRI->getEncodingValue(Inst.getOperand(0).getReg());
      unsigned Mask = MRI->getEncodingValue(Inst.getOperand(1).getReg());
      unsigned Index = MRI->getEncodingValue(
          Inst.getOperand(3 + X86::AddrIndexReg).getReg());
      if (Dest == Mask || Dest == Index || Mask == Index)
        return Warning(Ops[0]->getStartLoc(), "mask, index, and destination "
                                              "registers should be distinct");
    }
  } else if (isTCMMIMFP16PS(Opcode) || isTCMMRLFP16PS(Opcode) ||
             isTDPBF16PS(Opcode) || isTDPFP16PS(Opcode) || isTDPBSSD(Opcode) ||
             isTDPBSUD(Opcode) || isTDPBUSD(Opcode) || isTDPBUUD(Opcode)) {
    MCRegister SrcDest = Inst.getOperand(0).getReg();
    MCRegister Src1 = Inst.getOperand(2).getReg();
    MCRegister Src2 = Inst.getOperand(3).getReg();
    if (SrcDest == Src1 || SrcDest == Src2 || Src1 == Src2)
      return Error(Ops[0]->getStartLoc(), "all tmm registers must be distinct");
  }

  // High 8-bit regs (AH/BH/CH/DH) are incompatible with encodings that imply
  // extended prefixes:
  //  * Legacy path that would emit a REX (e.g. uses r8..r15 or sil/dil/bpl/spl)
  //  * EVEX
  //  * REX2
  // VEX/XOP don't use REX; they are excluded from the legacy check.
  const unsigned Enc = TSFlags & X86II::EncodingMask;
  if (Enc != X86II::VEX && Enc != X86II::XOP) {
    MCRegister HReg;
    bool UsesRex = TSFlags & X86II::REX_W;
    unsigned NumOps = Inst.getNumOperands();
    for (unsigned i = 0; i != NumOps; ++i) {
      const MCOperand &MO = Inst.getOperand(i);
      if (!MO.isReg())
        continue;
      MCRegister Reg = MO.getReg();
      if (Reg == X86::AH || Reg == X86::BH || Reg == X86::CH || Reg == X86::DH)
        HReg = Reg;
      if (X86II::isX86_64NonExtLowByteReg(Reg) ||
          X86II::isX86_64ExtendedReg(Reg))
        UsesRex = true;
    }

    if (HReg &&
        (Enc == X86II::EVEX || ForcedOpcodePrefix == OpcodePrefix_REX2 ||
         ForcedOpcodePrefix == OpcodePrefix_REX || UsesRex)) {
      StringRef RegName = X86IntelInstPrinter::getRegisterName(HReg);
      return Error(Ops[0]->getStartLoc(),
                   "can't encode '" + RegName.str() +
                       "' in an instruction requiring EVEX/REX2/REX prefix");
    }
  }

  if ((Opcode == X86::PREFETCHIT0 || Opcode == X86::PREFETCHIT1)) {
    const MCOperand &MO = Inst.getOperand(X86::AddrBaseReg);
    if (!MO.isReg() || MO.getReg() != X86::RIP)
      return Warning(
          Ops[0]->getStartLoc(),
          Twine((Inst.getOpcode() == X86::PREFETCHIT0 ? "'prefetchit0'"
                                                      : "'prefetchit1'")) +
              " only supports RIP-relative address");
  }
  return false;
}

void X86AsmParser::emitWarningForSpecialLVIInstruction(SMLoc Loc) {
  Warning(Loc, "Instruction may be vulnerable to LVI and "
               "requires manual mitigation");
  Note(SMLoc(), "See https://software.intel.com/"
                "security-software-guidance/insights/"
                "deep-dive-load-value-injection#specialinstructions"
                " for more information");
}

/// RET instructions and also instructions that indirect calls/jumps from memory
/// combine a load and a branch within a single instruction. To mitigate these
/// instructions against LVI, they must be decomposed into separate load and
/// branch instructions, with an LFENCE in between. For more details, see:
/// - X86LoadValueInjectionRetHardening.cpp
/// - X86LoadValueInjectionIndirectThunks.cpp
/// - https://software.intel.com/security-software-guidance/insights/deep-dive-load-value-injection
///
/// Returns `true` if a mitigation was applied or warning was emitted.
void X86AsmParser::applyLVICFIMitigation(MCInst &Inst, MCStreamer &Out) {
  // Information on control-flow instructions that require manual mitigation can
  // be found here:
  // https://software.intel.com/security-software-guidance/insights/deep-dive-load-value-injection#specialinstructions
  switch (Inst.getOpcode()) {
  case X86::RET16:
  case X86::RET32:
  case X86::RET64:
  case X86::RETI16:
  case X86::RETI32:
  case X86::RETI64: {
    MCInst ShlInst, FenceInst;
    bool Parse32 = is32BitMode() || Code16GCC;
    MCRegister Basereg =
        is64BitMode() ? X86::RSP : (Parse32 ? X86::ESP : X86::SP);
    const MCExpr *Disp = MCConstantExpr::create(0, getContext());
    auto ShlMemOp = X86Operand::CreateMem(getPointerWidth(), /*SegReg=*/0, Disp,
                                          /*BaseReg=*/Basereg, /*IndexReg=*/0,
                                          /*Scale=*/1, SMLoc{}, SMLoc{}, 0);
    ShlInst.setOpcode(X86::SHL64mi);
    ShlMemOp->addMemOperands(ShlInst, 5);
    ShlInst.addOperand(MCOperand::createImm(0));
    FenceInst.setOpcode(X86::LFENCE);
    Out.emitInstruction(ShlInst, getSTI());
    Out.emitInstruction(FenceInst, getSTI());
    return;
  }
  case X86::JMP16m:
  case X86::JMP32m:
  case X86::JMP64m:
  case X86::CALL16m:
  case X86::CALL32m:
  case X86::CALL64m:
    emitWarningForSpecialLVIInstruction(Inst.getLoc());
    return;
  }
}

/// To mitigate LVI, every instruction that performs a load can be followed by
/// an LFENCE instruction to squash any potential mis-speculation. There are
/// some instructions that require additional considerations, and may requre
/// manual mitigation. For more details, see:
/// https://software.intel.com/security-software-guidance/insights/deep-dive-load-value-injection
///
/// Returns `true` if a mitigation was applied or warning was emitted.
void X86AsmParser::applyLVILoadHardeningMitigation(MCInst &Inst,
                                                   MCStreamer &Out) {
  auto Opcode = Inst.getOpcode();
  auto Flags = Inst.getFlags();
  if ((Flags & X86::IP_HAS_REPEAT) || (Flags & X86::IP_HAS_REPEAT_NE)) {
    // Information on REP string instructions that require manual mitigation can
    // be found here:
    // https://software.intel.com/security-software-guidance/insights/deep-dive-load-value-injection#specialinstructions
    switch (Opcode) {
    case X86::CMPSB:
    case X86::CMPSW:
    case X86::CMPSL:
    case X86::CMPSQ:
    case X86::SCASB:
    case X86::SCASW:
    case X86::SCASL:
    case X86::SCASQ:
      emitWarningForSpecialLVIInstruction(Inst.getLoc());
      return;
    }
  } else if (Opcode == X86::REP_PREFIX || Opcode == X86::REPNE_PREFIX) {
    // If a REP instruction is found on its own line, it may or may not be
    // followed by a vulnerable instruction. Emit a warning just in case.
    emitWarningForSpecialLVIInstruction(Inst.getLoc());
    return;
  }

  const MCInstrDesc &MCID = MII.get(Inst.getOpcode());

  // Can't mitigate after terminators or calls. A control flow change may have
  // already occurred.
  if (MCID.isTerminator() || MCID.isCall())
    return;

  // LFENCE has the mayLoad property, don't double fence.
  if (MCID.mayLoad() && Inst.getOpcode() != X86::LFENCE) {
    MCInst FenceInst;
    FenceInst.setOpcode(X86::LFENCE);
    Out.emitInstruction(FenceInst, getSTI());
  }
}

void X86AsmParser::emitInstruction(MCInst &Inst, OperandVector &Operands,
                                   MCStreamer &Out) {
  if (LVIInlineAsmHardening &&
      getSTI().hasFeature(X86::FeatureLVIControlFlowIntegrity))
    applyLVICFIMitigation(Inst, Out);

  if (MasmFwdLabelMov &&
      (Inst.getOpcode() == X86::MOV64rm || Inst.getOpcode() == X86::MOV32rm))
    Inst.setFlags(Inst.getFlags() | X86::IP_MASM_FWD_LABEL);
  MasmFwdLabelMov = false;
  if (getTargetOptions().X86MasmEncoding && !MasmLabelImm.empty()) {
    // A 'name:' label as an address constant (parseIntelOperand): ML64.EXE
    // takes it as imm64 for mov r64 and as imm32 + ADDR32 for 32-bit forms;
    // the other forms are its errors A2024/A2070/A2084.
    // (judged by the imm32 form: add eax, lab matches ADD32ri8 first)
    unsigned Opc = X86::getOpcodeForLongImmediateForm(Inst.getOpcode());
    uint64_t TSFlags = MII.get(Opc).TSFlags;
    StringRef Mn = static_cast<X86Operand &>(*Operands[0]).isToken()
                       ? static_cast<X86Operand &>(*Operands[0]).getToken()
                       : StringRef();
    SMLoc Loc = Operands[0]->getStartLoc();
    StringRef Label = MasmLabelImm;
    MasmLabelImm = StringRef();
    if (Opc != X86::MOV64ri32 && Opc != X86::MOV64ri) {
      bool Push = Mn.starts_with_insensitive("push");
      bool Imul3 = Mn.equals_insensitive("imul") && Operands.size() == 4;
      if (Push || Imul3) {
        Error(Loc, "invalid instruction operands: label '" + Label +
                       "' is an address constant here (ML64.EXE A2070)");
        return;
      }
      if (TSFlags & X86II::REX_W) {
        Error(Loc, "constant value too large: label '" + Label +
                       "' is a 64-bit address constant here (ML64.EXE A2084)");
        return;
      }
      unsigned ImmSize = X86II::getSizeOfImm(TSFlags);
      if (ImmSize != 4) {
        if (Mn.equals_insensitive("mov") && ImmSize == 2)
          Error(Loc, "invalid operand size for instruction: label '" + Label +
                         "' is an address constant here (ML64.EXE A2024)");
        else
          Error(Loc, "invalid instruction operands: label '" + Label +
                         "' is an address constant here (ML64.EXE A2070)");
        return;
      }
      // imm32 + ADDR32 in ML64.EXE's form (add eax, lab = 05 + ADDR32).
      Inst.setOpcode(Opc);
      X86::optimizeToFixedRegisterOrShortImmediateForm(Inst);
    }
  }
  if (getTargetOptions().X86MasmEncoding) {
    // mov r64, 0FFFFFFFFFFFFFFFFh: ML64.EXE treats the value as the positive
    // 2^64-1, so it does not fit a sign-extended imm32: 48 b8 + imm64
    // (mov rax, -1 stays 48 c7 c0 ff ff ff ff).
    // xlat byte ptr gs:[ebx] = 67 65 d7 (LLVM drops the operand: d7).
    if (Inst.getOpcode() == X86::XLAT) {
      if (MasmXlatAdSize)
        Out.emitInstruction(MCInstBuilder(X86::ADDR32_PREFIX), getSTI());
      unsigned SegPrefix = MasmXlatSeg == X86::FS   ? X86::FS_PREFIX
                           : MasmXlatSeg == X86::GS ? X86::GS_PREFIX
                           : MasmXlatSeg == X86::ES ? X86::ES_PREFIX
                           : MasmXlatSeg == X86::CS ? X86::CS_PREFIX
                           : MasmXlatSeg == X86::SS ? X86::SS_PREFIX
                                                    : 0;
      if (SegPrefix)
        Out.emitInstruction(MCInstBuilder(SegPrefix), getSTI());
    }
    MasmXlatSeg = MCRegister();
    MasmXlatAdSize = false;
    if (Inst.getOpcode() == X86::MOV64ri32 && Operands.size() == 3) {
      X86Operand &Src = static_cast<X86Operand &>(*Operands[2]);
      // ML64.EXE reserves 8 bytes for the distance of labels it does not know.
      MCValue Value;
      if (Src.isImm() &&
          (Src.Imm.MasmSize == 8 || Src.Imm.MasmWide ||
           (!isa<MCConstantExpr>(Src.getImm()) &&
            (!Src.getImm()->evaluateAsRelocatable(Value, nullptr) ||
             Value.getSubSym()))))
        Inst.setOpcode(X86::MOV64ri);
    }
    X86Operand &Op0 = static_cast<X86Operand &>(*Operands[0]);
    // EXTERN name:ABS is a constant of 32 bits, also as an address.
    const bool IsExternalConstant =
        is64BitMode() && any_of(drop_begin(Operands), [&](const auto &Operand) {
          const auto &O = static_cast<const X86Operand &>(*Operand);
          const MCExpr *E = O.isImm()   ? O.getImm()
                            : O.isMem() ? O.getMemDisp()
                                        : nullptr;
          if (const auto *Sum = dyn_cast_if_present<MCBinaryExpr>(E))
            E = Sum->getLHS();
          const auto *Ref = dyn_cast_if_present<MCSymbolRefExpr>(E);
          return Ref &&
                 getParser().isMasmExternalConstant(Ref->getSymbol().getName());
        });
    X86::rewriteForMasmEncoding(Inst, MII, is64BitMode(),
                                Op0.isToken() ? Op0.getToken() : "",
                                IsExternalConstant);
    if (MasmNearBranch && Inst.getOpcode() == X86::JMP_1)
      Inst.setOpcode(X86::JMP_4);
    else if (MasmNearBranch && Inst.getOpcode() == X86::JCC_1)
      Inst.setOpcode(X86::JCC_4);
    // An explicit {load}/{store} wins over ML64.EXE's reg,reg direction.
    if (ForcedOpcodeForm != OpcodeForm_Default)
      applyForcedOpcodeForm(Inst);
  }

  Out.emitInstruction(Inst, getSTI());

  if (LVIInlineAsmHardening &&
      getSTI().hasFeature(X86::FeatureLVILoadHardening))
    applyLVILoadHardeningMitigation(Inst, Out);
}

static unsigned getPrefixes(OperandVector &Operands) {
  unsigned Result = 0;
  X86Operand &Prefix = static_cast<X86Operand &>(*Operands.back());
  if (Prefix.isPrefix()) {
    Result = Prefix.getPrefix();
    Operands.pop_back();
  }
  return Result;
}

bool X86AsmParser::matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                                           OperandVector &Operands,
                                           MCStreamer &Out, uint64_t &ErrorInfo,
                                           bool MatchingInlineAsm) {
  assert(!Operands.empty() && "Unexpect empty operand list!");
  assert((*Operands[0]).isToken() && "Leading operand should always be a mnemonic!");

  // First, handle aliases that expand to multiple instructions.
  MatchFPUWaitAlias(IDLoc, static_cast<X86Operand &>(*Operands[0]), Operands,
                    Out, MatchingInlineAsm);
  unsigned Prefixes = getPrefixes(Operands);

  MCInst Inst;

  // If REX/REX2/VEX/EVEX encoding is forced, we need to pass the USE_* flag to
  // the encoder and printer.
  if (ForcedOpcodePrefix == OpcodePrefix_REX)
    Prefixes |= X86::IP_USE_REX;
  else if (ForcedOpcodePrefix == OpcodePrefix_REX2)
    Prefixes |= X86::IP_USE_REX2;
  else if (ForcedOpcodePrefix == OpcodePrefix_VEX)
    Prefixes |= X86::IP_USE_VEX;
  else if (ForcedOpcodePrefix == OpcodePrefix_VEX2)
    Prefixes |= X86::IP_USE_VEX2;
  else if (ForcedOpcodePrefix == OpcodePrefix_VEX3)
    Prefixes |= X86::IP_USE_VEX3;
  else if (ForcedOpcodePrefix == OpcodePrefix_EVEX)
    Prefixes |= X86::IP_USE_EVEX;

  // Set encoded flags for {disp8} and {disp32}.
  if (ForcedDispEncoding == DispEncoding_Disp8)
    Prefixes |= X86::IP_USE_DISP8;
  else if (ForcedDispEncoding == DispEncoding_Disp32)
    Prefixes |= X86::IP_USE_DISP32;

  if (Prefixes)
    Inst.setFlags(Prefixes);

  return isParsingIntelSyntax()
             ? matchAndEmitIntelInstruction(IDLoc, Opcode, Inst, Operands, Out,
                                            ErrorInfo, MatchingInlineAsm)
             : matchAndEmitATTInstruction(IDLoc, Opcode, Inst, Operands, Out,
                                          ErrorInfo, MatchingInlineAsm);
}

void X86AsmParser::MatchFPUWaitAlias(SMLoc IDLoc, X86Operand &Op,
                                     OperandVector &Operands, MCStreamer &Out,
                                     bool MatchingInlineAsm) {
  // FIXME: This should be replaced with a real .td file alias mechanism.
  // Also, MatchInstructionImpl should actually *do* the EmitInstruction
  // call.
  const char *Repl = StringSwitch<const char *>(Op.getToken())
                         .Case("finit", "fninit")
                         .Case("fsave", "fnsave")
                         .Case("fstcw", "fnstcw")
                         .Case("fstcww", "fnstcw")
                         .Case("fstenv", "fnstenv")
                         .Case("fstsw", "fnstsw")
                         .Case("fstsww", "fnstsw")
                         .Case("fclex", "fnclex")
                         .Default(nullptr);
  if (Repl) {
    MCInst Inst;
    Inst.setOpcode(X86::WAIT);
    Inst.setLoc(IDLoc);
    if (!MatchingInlineAsm)
      emitInstruction(Inst, Operands, Out);
    Operands[0] = X86Operand::CreateToken(Repl, IDLoc);
  }
}

bool X86AsmParser::ErrorMissingFeature(SMLoc IDLoc,
                                       const FeatureBitset &MissingFeatures,
                                       bool MatchingInlineAsm) {
  assert(MissingFeatures.any() && "Unknown missing feature!");
  SmallString<126> Msg;
  raw_svector_ostream OS(Msg);
  OS << "instruction requires:";
  for (unsigned Feature : MissingFeatures)
    OS << ' ' << getSubtargetFeatureName(Feature);
  return Error(IDLoc, OS.str(), SMRange(), MatchingInlineAsm);
}

unsigned X86AsmParser::checkTargetMatchPredicate(MCInst &Inst) {
  unsigned Opc = Inst.getOpcode();
  const MCInstrDesc &MCID = MII.get(Opc);
  uint64_t TSFlags = MCID.TSFlags;

  if (UseApxExtendedReg && !X86II::canUseApxExtendedReg(MCID))
    return Match_Unsupported;
  if (ForcedNoFlag == !(TSFlags & X86II::EVEX_NF) && !X86::isCFCMOVCC(Opc))
    return Match_Unsupported;

  switch (ForcedOpcodePrefix) {
  case OpcodePrefix_Default:
    break;
  case OpcodePrefix_REX:
  case OpcodePrefix_REX2:
    if (TSFlags & X86II::EncodingMask)
      return Match_Unsupported;
    break;
  case OpcodePrefix_VEX:
  case OpcodePrefix_VEX2:
  case OpcodePrefix_VEX3:
    if ((TSFlags & X86II::EncodingMask) != X86II::VEX)
      return Match_Unsupported;
    break;
  case OpcodePrefix_EVEX:
    if (is64BitMode() && (TSFlags & X86II::EncodingMask) != X86II::EVEX &&
        !X86::isCMP(Opc) && !X86::isTEST(Opc))
      return Match_Unsupported;
    if (!is64BitMode() && (TSFlags & X86II::EncodingMask) != X86II::EVEX)
      return Match_Unsupported;
    break;
  }

  if ((TSFlags & X86II::ExplicitOpPrefixMask) == X86II::ExplicitVEXPrefix &&
      (ForcedOpcodePrefix != OpcodePrefix_VEX &&
       ForcedOpcodePrefix != OpcodePrefix_VEX2 &&
       ForcedOpcodePrefix != OpcodePrefix_VEX3))
    return Match_Unsupported;

  return Match_Success;
}

bool X86AsmParser::matchAndEmitATTInstruction(
    SMLoc IDLoc, unsigned &Opcode, MCInst &Inst, OperandVector &Operands,
    MCStreamer &Out, uint64_t &ErrorInfo, bool MatchingInlineAsm) {
  X86Operand &Op = static_cast<X86Operand &>(*Operands[0]);
  SMRange EmptyRange;
  // In 16-bit mode, if data32 is specified, temporarily switch to 32-bit mode
  // when matching the instruction.
  if (ForcedDataPrefix == X86::Is32Bit)
    SwitchMode(X86::Is32Bit);
  // First, try a direct match.
  FeatureBitset MissingFeatures;
  unsigned OriginalError = MatchInstruction(Operands, Inst, ErrorInfo,
                                            MissingFeatures, MatchingInlineAsm,
                                            isParsingIntelSyntax());
  if (ForcedDataPrefix == X86::Is32Bit) {
    SwitchMode(X86::Is16Bit);
    ForcedDataPrefix = 0;
  }
  switch (OriginalError) {
  default: llvm_unreachable("Unexpected match result!");
  case Match_Success:
    if (!MatchingInlineAsm && validateInstruction(Inst, Operands))
      return true;
    // Some instructions need post-processing to, for example, tweak which
    // encoding is selected. Loop on it while changes happen so the
    // individual transformations can chain off each other.
    if (!MatchingInlineAsm)
      while (processInstruction(Inst, Operands))
        ;

    Inst.setLoc(IDLoc);
    if (!MatchingInlineAsm)
      emitInstruction(Inst, Operands, Out);
    Opcode = Inst.getOpcode();
    return false;
  case Match_InvalidImmUnsignedi4: {
    SMLoc ErrorLoc = ((X86Operand &)*Operands[ErrorInfo]).getStartLoc();
    if (ErrorLoc == SMLoc())
      ErrorLoc = IDLoc;
    return Error(ErrorLoc, "immediate must be an integer in range [0, 15]",
                 EmptyRange, MatchingInlineAsm);
  }
  case Match_InvalidImmUnsignedi6: {
    SMLoc ErrorLoc = ((X86Operand &)*Operands[ErrorInfo]).getStartLoc();
    if (ErrorLoc == SMLoc())
      ErrorLoc = IDLoc;
    return Error(ErrorLoc, "immediate must be an integer in range [0, 63]",
                 EmptyRange, MatchingInlineAsm);
  }
  case Match_MissingFeature:
    return ErrorMissingFeature(IDLoc, MissingFeatures, MatchingInlineAsm);
  case Match_InvalidOperand:
  case Match_MnemonicFail:
  case Match_Unsupported:
    break;
  }
  if (Op.getToken().empty()) {
    Error(IDLoc, "instruction must have size higher than 0", EmptyRange,
          MatchingInlineAsm);
    return true;
  }

  // FIXME: Ideally, we would only attempt suffix matches for things which are
  // valid prefixes, and we could just infer the right unambiguous
  // type. However, that requires substantially more matcher support than the
  // following hack.

  // Change the operand to point to a temporary token.
  StringRef Base = Op.getToken();
  SmallString<16> Tmp;
  Tmp += Base;
  Tmp += ' ';
  Op.setTokenValue(Tmp);

  // If this instruction starts with an 'f', then it is a floating point stack
  // instruction.  These come in up to three forms for 32-bit, 64-bit, and
  // 80-bit floating point, which use the suffixes s,l,t respectively.
  //
  // Otherwise, we assume that this may be an integer instruction, which comes
  // in 8/16/32/64-bit forms using the b,w,l,q suffixes respectively.
  const char *Suffixes = Base[0] != 'f' ? "bwlq" : "slt\0";
  // MemSize corresponding to Suffixes.  { 8, 16, 32, 64 }    { 32, 64, 80, 0 }
  const char *MemSize = Base[0] != 'f' ? "\x08\x10\x20\x40" : "\x20\x40\x50\0";

  // Check for the various suffix matches.
  uint64_t ErrorInfoIgnore;
  FeatureBitset ErrorInfoMissingFeatures; // Init suppresses compiler warnings.
  unsigned Match[4];

  // Some instruction like VPMULDQ is NOT the variant of VPMULD but a new one.
  // So we should make sure the suffix matcher only works for memory variant
  // that has the same size with the suffix.
  // FIXME: This flag is a workaround for legacy instructions that didn't
  // declare non suffix variant assembly.
  bool HasVectorReg = false;
  X86Operand *MemOp = nullptr;
  for (const auto &Op : Operands) {
    X86Operand *X86Op = static_cast<X86Operand *>(Op.get());
    if (X86Op->isVectorReg())
      HasVectorReg = true;
    else if (X86Op->isMem()) {
      MemOp = X86Op;
      assert(MemOp->Mem.Size == 0 && "Memory size always 0 under ATT syntax");
      // Have we found an unqualified memory operand,
      // break. IA allows only one memory operand.
      break;
    }
  }

  for (unsigned I = 0, E = std::size(Match); I != E; ++I) {
    Tmp.back() = Suffixes[I];
    if (MemOp && HasVectorReg)
      MemOp->Mem.Size = MemSize[I];
    Match[I] = Match_MnemonicFail;
    if (MemOp || !HasVectorReg) {
      Match[I] =
          MatchInstruction(Operands, Inst, ErrorInfoIgnore, MissingFeatures,
                           MatchingInlineAsm, isParsingIntelSyntax());
      // If this returned as a missing feature failure, remember that.
      if (Match[I] == Match_MissingFeature)
        ErrorInfoMissingFeatures = MissingFeatures;
    }
  }

  // Restore the old token.
  Op.setTokenValue(Base);

  // If exactly one matched, then we treat that as a successful match (and the
  // instruction will already have been filled in correctly, since the failing
  // matches won't have modified it).
  unsigned NumSuccessfulMatches = llvm::count(Match, Match_Success);
  if (NumSuccessfulMatches == 1) {
    if (!MatchingInlineAsm && validateInstruction(Inst, Operands))
      return true;
    // Some instructions need post-processing to, for example, tweak which
    // encoding is selected. Loop on it while changes happen so the
    // individual transformations can chain off each other.
    if (!MatchingInlineAsm)
      while (processInstruction(Inst, Operands))
        ;

    Inst.setLoc(IDLoc);
    if (!MatchingInlineAsm)
      emitInstruction(Inst, Operands, Out);
    Opcode = Inst.getOpcode();
    return false;
  }

  // Otherwise, the match failed, try to produce a decent error message.

  // If we had multiple suffix matches, then identify this as an ambiguous
  // match.
  if (NumSuccessfulMatches > 1) {
    char MatchChars[4];
    unsigned NumMatches = 0;
    for (unsigned I = 0, E = std::size(Match); I != E; ++I)
      if (Match[I] == Match_Success)
        MatchChars[NumMatches++] = Suffixes[I];

    SmallString<126> Msg;
    raw_svector_ostream OS(Msg);
    OS << "ambiguous instructions require an explicit suffix (could be ";
    for (unsigned i = 0; i != NumMatches; ++i) {
      if (i != 0)
        OS << ", ";
      if (i + 1 == NumMatches)
        OS << "or ";
      OS << "'" << Base << MatchChars[i] << "'";
    }
    OS << ")";
    Error(IDLoc, OS.str(), EmptyRange, MatchingInlineAsm);
    return true;
  }

  // Okay, we know that none of the variants matched successfully.

  // If all of the instructions reported an invalid mnemonic, then the original
  // mnemonic was invalid.
  if (llvm::count(Match, Match_MnemonicFail) == 4) {
    if (OriginalError == Match_MnemonicFail)
      return Error(IDLoc, "invalid instruction mnemonic '" + Base + "'",
                   Op.getLocRange(), MatchingInlineAsm);

    if (OriginalError == Match_Unsupported)
      return Error(IDLoc, "unsupported instruction", EmptyRange,
                   MatchingInlineAsm);

    assert(OriginalError == Match_InvalidOperand && "Unexpected error");
    // Recover location info for the operand if we know which was the problem.
    if (ErrorInfo != ~0ULL) {
      if (ErrorInfo >= Operands.size())
        return Error(IDLoc, "too few operands for instruction", EmptyRange,
                     MatchingInlineAsm);

      X86Operand &Operand = (X86Operand &)*Operands[ErrorInfo];
      if (Operand.getStartLoc().isValid()) {
        SMRange OperandRange = Operand.getLocRange();
        return Error(Operand.getStartLoc(), "invalid operand for instruction",
                     OperandRange, MatchingInlineAsm);
      }
    }

    return Error(IDLoc, "invalid operand for instruction", EmptyRange,
                 MatchingInlineAsm);
  }

  // If one instruction matched as unsupported, report this as unsupported.
  if (llvm::count(Match, Match_Unsupported) == 1) {
    return Error(IDLoc, "unsupported instruction", EmptyRange,
                 MatchingInlineAsm);
  }

  // If one instruction matched with a missing feature, report this as a
  // missing feature.
  if (llvm::count(Match, Match_MissingFeature) == 1) {
    ErrorInfo = Match_MissingFeature;
    return ErrorMissingFeature(IDLoc, ErrorInfoMissingFeatures,
                               MatchingInlineAsm);
  }

  // If one instruction matched with an invalid operand, report this as an
  // operand failure.
  if (llvm::count(Match, Match_InvalidOperand) == 1) {
    return Error(IDLoc, "invalid operand for instruction", EmptyRange,
                 MatchingInlineAsm);
  }

  // If all of these were an outright failure, report it in a useless way.
  Error(IDLoc, "unknown use of instruction mnemonic without a size suffix",
        EmptyRange, MatchingInlineAsm);
  return true;
}

bool X86AsmParser::matchAndEmitIntelInstruction(
    SMLoc IDLoc, unsigned &Opcode, MCInst &Inst, OperandVector &Operands,
    MCStreamer &Out, uint64_t &ErrorInfo, bool MatchingInlineAsm) {
  X86Operand &Op = static_cast<X86Operand &>(*Operands[0]);
  SMRange EmptyRange;
  // Find one unsized memory operand, if present.
  X86Operand *UnsizedMemOp = nullptr;
  for (const auto &Op : Operands) {
    X86Operand *X86Op = static_cast<X86Operand *>(Op.get());
    if (X86Op->isMemUnsized()) {
      UnsizedMemOp = X86Op;
      // Have we found an unqualified memory operand,
      // break. IA allows only one memory operand.
      break;
    }
  }

  // Allow some instructions to have implicitly pointer-sized operands.  This is
  // compatible with gas.
  StringRef Mnemonic = (static_cast<X86Operand &>(*Operands[0])).getToken();

  // ML.EXE and ML64.EXE: an immediate of 32 bits or less takes a typed value
  // (LOW32 0 + 100000005h), a value whose weak type is gone, and a negative
  // number of up to 32 bits (ADD EBX, -0FFFFFFFFh) modulo 2^32. Only MOV of a
  // 64-bit register has room for all 64 bits; a 64-bit operation and PUSH
  // take the negative number under /ml64-bugcompat only (ML64-BUG(imm32-sext)).
  if (getParser().isParsingMasm()) {
    if (checkMasmOperands(IDLoc, Operands) ||
        (MasmBroadcast && addMasmBroadcast(Operands)))
      return true;
    const bool Push = Mnemonic.equals_insensitive("push");
    auto IsReg64 = [](const X86Operand &O) {
      return O.isReg() &&
             getX86MCRegisterClass(X86::GR64RegClassID).contains(O.getReg());
    };
    bool Has64 = false;
    for (const auto &Operand : drop_begin(Operands)) {
      const auto &O = static_cast<const X86Operand &>(*Operand);
      Has64 |= IsReg64(O) || (O.isMem() && O.Mem.Size == 64);
    }
    const bool MovReg64 =
        Mnemonic.equals_insensitive("mov") && Operands.size() == 3 &&
        IsReg64(static_cast<X86Operand &>(*Operands[1]));
    for (const auto &Operand : drop_begin(Operands)) {
      auto &O = static_cast<X86Operand &>(*Operand);
      const auto *CE =
          O.isImm() ? dyn_cast<MCConstantExpr>(O.getImm()) : nullptr;
      if (!CE)
        continue;
      if (O.Imm.MasmOverflow32 && !Push)
        return Error(O.getStartLoc(), "constant value does not fit in 32 bits",
                     O.getLocRange());
      const int64_t Value = CE->getValue();
      // ML64.EXE: the result of NOT is not cut to 32 bits.
      if (is64BitMode() && O.Imm.MasmNot && !Has64 && !MovReg64 && !Push &&
          !isInt<32>(Value) && !isUInt<32>(Value))
        return Error(O.getStartLoc(), "A2084:constant value too large",
                     O.getLocRange());
      // ML64.EXE: a positive value of more than 32 bits (an EQU of NOT) is not
      // cut either.
      if (is64BitMode() && !O.Imm.MasmNeg && !O.Imm.MasmType &&
          !O.Imm.MasmTrunc && !Has64 && !MovReg64 && !Push &&
          !isInt<32>(Value) && !isUInt<32>(Value))
        return Error(O.getStartLoc(),
                     "A2022:instruction operands must be the same size",
                     O.getLocRange());
      const bool Cut =
          !MovReg64 &&
          (O.Imm.MasmTrunc || O.Imm.MasmType ||
           (is64BitMode() && !Has64 && !Push && Value < INT32_MIN &&
            Value >= -int64_t(UINT32_MAX)));
      if (Cut && !isInt<32>(Value))
        O.Imm.Val = MCConstantExpr::create(int32_t(Value), getContext());
    }
  }
  if (UnsizedMemOp) {
    static const char *const PtrSizedInstrs[] = {"call", "jmp", "push", "pop"};
    for (const char *Instr : PtrSizedInstrs) {
      if (Mnemonic == Instr) {
        UnsizedMemOp->Mem.Size = getPointerWidth();
        break;
      }
    }
  }

  SmallVector<unsigned, 8> Match;
  FeatureBitset ErrorInfoMissingFeatures;
  FeatureBitset MissingFeatures;
  StringRef Base = (static_cast<X86Operand &>(*Operands[0])).getToken();

  if (getParser().isParsingMasm()) {
    // ML64.EXE: a 32-bit address lets the distance of two labels be a BYTE,
    // up to the next instruction with a WORD operand.
    auto OperandBits = [&](const X86Operand &Op) -> unsigned {
      return Op.isReg() ? RegSizeInBits(*getContext().getRegisterInfo(),
                                        Op.getReg())
             : Op.isMem() ? Op.Mem.Size
                          : 0;
    };
    for (const auto &O : drop_begin(Operands))
      if (OperandBits(static_cast<X86Operand &>(*O)) == 16)
        MasmSeen32BitAddress = false;
    for (const auto &O : drop_begin(Operands)) {
      auto *X86Op = static_cast<X86Operand *>(O.get());
      // ML.EXE and ML64.EXE: the distance of two labels is not a count or a
      // factor; ENTER needs a size it knows now.
      if (X86Op->isImm() && X86Op->Imm.MasmDistance && is64BitMode() &&
          isa<MCConstantExpr>(X86Op->getImm())) {
        // ML64.EXE: it has the type of a DWORD.
        for (const auto &Other : drop_begin(Operands)) {
          const unsigned OtherSize =
              OperandBits(static_cast<X86Operand &>(*Other));
          if ((OtherSize == 8 && !MasmSeen32BitAddress) || OtherSize == 16)
            return Error(X86Op->getStartLoc(),
                         "A2024:invalid operand size for instruction");
        }
        if (Mnemonic.equals_insensitive("push"))
          return Error(X86Op->getStartLoc(),
                       "A2070:invalid instruction operands");
      }
      if (X86Op->isImm() && X86Op->Imm.MasmDistance &&
          (Mnemonic.equals_insensitive("imul") ||
           StringSwitch<bool>(Mnemonic.lower())
               .Cases({"shl", "shr", "sal", "sar", "rol", "ror", "rcl", "rcr"},
                      true)
               .Default(false)) &&
          !isa<MCSymbolRefExpr>(X86Op->getImm()))
        return Error(X86Op->getStartLoc(), "A2070:invalid instruction operands");
      const auto *Count =
          X86Op->isImm() ? dyn_cast<MCBinaryExpr>(X86Op->getImm()) : nullptr;
      if (Count && Mnemonic.equals_insensitive("enter") &&
          !(isa<MCSymbolRefExpr>(Count->getLHS()) &&
            isa<MCConstantExpr>(Count->getRHS())))
        return Error(X86Op->getStartLoc(),
                     "A2023:instruction operand must have size");
      // ML.EXE: LEA of no memory; a branch to a number.
      if (X86Op->isImm() && Mnemonic.equals_insensitive("lea"))
        return Error(X86Op->getStartLoc(), "A2070:invalid instruction operands");
      if (X86Op->isImm() && isa<MCConstantExpr>(X86Op->getImm()) &&
          (Mnemonic.equals_insensitive("jmp") ||
           (Mnemonic.size() > 1 && (Mnemonic[0] == 'j' || Mnemonic[0] == 'J') &&
            !Mnemonic.equals_insensitive("jmp"))))
        return Error(X86Op->getStartLoc(),
                     "A2076:jump destination must specify a label");
      // A constant of EXTERN: ML64.EXE, not a WORD; ML.EXE, not a BYTE; no
      // branch goes there.
      const MCExpr *ImmSym = X86Op->isImm() ? X86Op->getImm() : nullptr;
      if (const auto *Sum = dyn_cast_or_null<MCBinaryExpr>(ImmSym))
        if (isa<MCConstantExpr>(Sum->getRHS()))
          ImmSym = Sum->getLHS();
      if (ImmSym)
        if (const auto *SRE = dyn_cast<MCSymbolRefExpr>(ImmSym)) {
          StringRef SymName = SRE->getSymbol().getName();
          if (!is64BitMode() && SymName.starts_with("_") &&
              !getParser().isMasmExternalConstant(SymName))
            SymName = SymName.drop_front();
          if (getParser().isMasmExternalConstant(SymName)) {
            if (Mnemonic.starts_with_insensitive("j") ||
                Mnemonic.equals_insensitive("call"))
              return Error(X86Op->getStartLoc(),
                           "A2070:invalid instruction operands");
            const std::string Lower = Mnemonic.lower();
            if (StringRef(Lower).starts_with("ret") ||
                (Lower == "imul" && OperandBits(static_cast<X86Operand &>(
                                        *Operands[1])) == 16))
              return Error(X86Op->getStartLoc(),
                           "A2070:invalid instruction operands");

            const bool IsArithmetic =
                StringSwitch<bool>(Lower)
                    .Cases({"mov", "add", "adc", "sub", "sbb"}, true)
                    .Cases({"and", "or", "xor", "cmp", "test"}, true)
                    .Default(false);
            for (const auto &Other : drop_begin(Operands)) {
              const unsigned Bits =
                  OperandBits(static_cast<X86Operand &>(*Other));
              if (is64BitMode() && Bits == 8 && IsArithmetic)
                return Error(X86Op->getStartLoc(),
                             "A2024:invalid operand size for instruction");
              if (is64BitMode() && Bits == 16)
                return Error(X86Op->getStartLoc(),
                             "A2024:invalid operand size for instruction");
              if (!is64BitMode() && Bits == 8)
                return Error(X86Op->getStartLoc(),
                             "A2004:symbol type conflict");
            }
            if (!is64BitMode() &&
                StringSwitch<bool>(Mnemonic.lower())
                    .Cases({"shl", "shr", "sal", "sar", "rol", "ror", "rcl",
                            "rcr"},
                           true)
                    .Default(false))
              return Error(X86Op->getStartLoc(), "A2004:symbol type conflict");
          }
        }
      if (!X86Op->isMem())
        continue;
      // ML.EXE: no immediate goes to memory of another size than 1, 2, 4 or 8
      // bytes, nor does PUSH or POP take it.
      const unsigned MemSize = X86Op->Mem.Size;
      if (MemSize && MemSize != 8 && MemSize != 16 && MemSize != 32 &&
          MemSize != 64 &&
          ((Operands.size() == 3 && X86Op == Operands[1].get() &&
            static_cast<X86Operand &>(*Operands[2]).isImm()) ||
           (Operands.size() == 2 && (Mnemonic.equals_insensitive("push") ||
                                     Mnemonic.equals_insensitive("pop")))))
        return Error(X86Op->getStartLoc(),
                     "A2070:invalid instruction operands");
      // ML.EXE: an element stands for the whole operand.
      if (!MasmBroadcast && isMasmElementSize(Mnemonic, MemSize)) {
        unsigned Full = 0;
        for (const auto &Other : drop_begin(Operands)) {
          const auto &O = static_cast<const X86Operand &>(*Other);
          if (O.isReg() && !isMasmGPR(O))
            Full = std::max(
                Full, getMasmOperandBits(O, *getContext().getRegisterInfo()));
        }
        // (Half a register, and the count of a shift.)
        if (Mnemonic == "vinsertf128" ||
            (Full > 128 && StringSwitch<bool>(Mnemonic)
                               .Cases({"vpslld", "vpsllw", "vpsllq"}, true)
                               .Cases({"vpsrld", "vpsrlq", "vpsrad"}, true)
                               .Default(false)))
          Full = 128;
        if (Full)
          X86Op->Mem.Size = Full;
      }
      // ML.EXE: ASSUME ERROR (FS and GS with .MODEL FLAT).
      if (!is64BitMode() && X86Op->getMemSegReg()) {
        const int Index = StringSwitch<int>(X86IntelInstPrinter::getRegisterName(
                                                X86Op->getMemSegReg()))
                              .Case("es", 0)
                              .Case("cs", 1)
                              .Case("ss", 2)
                              .Case("ds", 3)
                              .Case("fs", 4)
                              .Case("gs", 5)
                              .Default(-1);
        if (Index >= 0 && getParser().isMasmSegmentError(Index))
          return Error(X86Op->getStartLoc(),
                       "A2108:use of register assumed to ERROR");
      }
      // ML64.EXE: only FS and GS select a segment.
      const MCRegister Seg = X86Op->getMemSegReg();
      if (is64BitMode() && (Seg == X86::DS || Seg == X86::ES ||
                            Seg == X86::SS || Seg == X86::CS))
        return Error(X86Op->getStartLoc(),
                     "A2202:illegal use of segment register");
      // ML64.EXE: no far CALL or JMP through a DWORD.
      if (is64BitMode() &&
          (Mnemonic.equals_insensitive("call") ||
           Mnemonic.equals_insensitive("jmp")) &&
          X86Op->Mem.Size == 32)
        return Error(X86Op->getStartLoc(),
                     "A2024:invalid operand size for instruction");
    }
  }

  // MASM PUSHW and PUSHD: the size of an immediate or of a segment register.
  bool MatchedPush = false;
  if (MasmPushSize && Operands.size() == 2) {
    auto *X86Op = static_cast<X86Operand *>(Operands[1].get());
    if (X86Op->isMem())
      return Error(X86Op->getStartLoc(),
                   "A2023:instruction operand must have size");
    if (MasmPushSize == 16 && (X86Op->isImm() || X86Op->isReg())) {
      if (X86Op->isImm()) {
        if (const auto *CE = dyn_cast<MCConstantExpr>(X86Op->getImm()))
          X86Op->Imm.Val =
              MCConstantExpr::create(int16_t(CE->getValue()), getContext());
        X86Op->Imm.MasmSize = 0;
      }
      unsigned SegmentPush = 0;
      if (X86Op->isReg())
        switch (X86Op->getReg().id()) {
        case X86::ES: SegmentPush = X86::PUSHES16; break;
        case X86::CS: SegmentPush = X86::PUSHCS16; break;
        case X86::SS: SegmentPush = X86::PUSHSS16; break;
        case X86::DS: SegmentPush = X86::PUSHDS16; break;
        case X86::FS: SegmentPush = X86::PUSHFS16; break;
        case X86::GS: SegmentPush = X86::PUSHGS16; break;
        }
      if (SegmentPush && !is64BitMode()) {
        Inst.clear();
        Inst.setOpcode(SegmentPush);
        Inst.setFlags(Inst.getFlags() | X86::IP_MASM_PUSHW);
        Match.push_back(Match_Success);
      } else {
        Op.setTokenValue("pushw");
        Match.push_back(MatchInstruction(Operands, Inst, ErrorInfo,
                                         MissingFeatures, MatchingInlineAsm,
                                         false /*isParsingIntelSyntax()*/));
        Op.setTokenValue(Base);
      }
      MatchedPush = true;
    }
  }

  // If unsized push has immediate operand we should default the default pointer
  // size for the size.
  if (!MatchedPush && Mnemonic == "push" && Operands.size() == 2) {
    auto *X86Op = static_cast<X86Operand *>(Operands[1].get());
    if (X86Op->isImm()) {
      // ML64.EXE: PUSH LOW 5 has a byte, PUSH LOW32 5 has not.
      // ML64-BUG(push-low) under /ml64-bugcompat: so PUSH LOW -1 is PUSH -1.
      if (X86Op->Imm.MasmSize == 1 && !X86Op->Imm.MasmWeak) {
        X86Op->Imm.MasmSize = 0;
        const auto *CE = dyn_cast<MCConstantExpr>(X86Op->getImm());
        if (CE && getTargetOptions().X86MasmBugCompat)
          X86Op->Imm.Val =
              MCConstantExpr::create(int8_t(CE->getValue()), getContext());
      }
      // A constant that does not fit falls through and lets the remainder take
      // care of it. A symbolic immediate (push offset sym) has the default
      // size too: unsuffixed it matches the 16-bit push first in 32-bit mode.
      const auto *CE = dyn_cast<MCConstantExpr>(X86Op->getImm());
      // ML.EXE and ML64.EXE: a WORD constant (LOWWORD of a typed operand, as
      // LOWWORD HIGH32 5) is pushed as a word: 66 68 iw.
      const bool PushWord = getParser().isParsingMasm() &&
                            X86Op->Imm.MasmSize == 2 && !X86Op->Imm.MasmWeak;
      unsigned Size = PushWord ? 16 : getPointerWidth();
      if (CE ? (isIntN(Size, CE->getValue()) || isUIntN(Size, CE->getValue()))
             : is32BitMode()) {
        SmallString<16> Tmp;
        Tmp += Base;
        Tmp += PushWord          ? "w"
               : is64BitMode()   ? "q"
               : is32BitMode()   ? "l"
               : is16BitMode()   ? "w"
                                 : " ";
        Op.setTokenValue(Tmp);
        // Do match in ATT mode to allow explicit suffix usage.
        Match.push_back(MatchInstruction(Operands, Inst, ErrorInfo,
                                         MissingFeatures, MatchingInlineAsm,
                                         false /*isParsingIntelSyntax()*/));
        Op.setTokenValue(Base);
      }
    }
  }

  // If an unsized memory operand is present, try to match with each memory
  // operand size.  In Intel assembly, the size is not part of the instruction
  // mnemonic.
  if (UnsizedMemOp && UnsizedMemOp->isMemUnsized()) {
    static const unsigned MopSizes[] = {8, 16, 32, 64, 80, 128, 256, 512};
    for (unsigned Size : MopSizes) {
      UnsizedMemOp->Mem.Size = Size;
      uint64_t ErrorInfoIgnore;
      unsigned LastOpcode = Inst.getOpcode();
      unsigned M = MatchInstruction(Operands, Inst, ErrorInfoIgnore,
                                    MissingFeatures, MatchingInlineAsm,
                                    isParsingIntelSyntax());
      if (Match.empty() || LastOpcode != Inst.getOpcode())
        Match.push_back(M);

      // If this returned as a missing feature failure, remember that.
      if (Match.back() == Match_MissingFeature)
        ErrorInfoMissingFeatures = MissingFeatures;
    }

    // Restore the size of the unsized memory operand if we modified it.
    UnsizedMemOp->Mem.Size = 0;
  }

  // If we haven't matched anything yet, this is not a basic integer or FPU
  // operation.  There shouldn't be any ambiguity in our mnemonic table, so try
  // matching with the unsized operand.
  if (Match.empty()) {
    Match.push_back(MatchInstruction(
        Operands, Inst, ErrorInfo, MissingFeatures, MatchingInlineAsm,
        isParsingIntelSyntax()));
    // If this returned as a missing feature failure, remember that.
    if (Match.back() == Match_MissingFeature)
      ErrorInfoMissingFeatures = MissingFeatures;
  }

  // Restore the size of the unsized memory operand if we modified it.
  if (UnsizedMemOp)
    UnsizedMemOp->Mem.Size = 0;

  // If it's a bad mnemonic, all results will be the same.
  if (Match.back() == Match_MnemonicFail) {
    return Error(IDLoc, "invalid instruction mnemonic '" + Mnemonic + "'",
                 Op.getLocRange(), MatchingInlineAsm);
  }

  unsigned NumSuccessfulMatches = llvm::count(Match, Match_Success);

  // If matching was ambiguous and we had size information from the frontend,
  // try again with that. This handles cases like "movxz eax, m8/m16".
  if (UnsizedMemOp && NumSuccessfulMatches > 1 &&
      UnsizedMemOp->getMemFrontendSize()) {
    UnsizedMemOp->Mem.Size = UnsizedMemOp->getMemFrontendSize();
    unsigned M = MatchInstruction(
        Operands, Inst, ErrorInfo, MissingFeatures, MatchingInlineAsm,
        isParsingIntelSyntax());
    if (M == Match_Success)
      NumSuccessfulMatches = 1;

    // Add a rewrite that encodes the size information we used from the
    // frontend.
    InstInfo->AsmRewrites->emplace_back(
        AOK_SizeDirective, UnsizedMemOp->getStartLoc(),
        /*Len=*/0, UnsizedMemOp->getMemFrontendSize());
  }

  // If exactly one matched, then we treat that as a successful match (and the
  // instruction will already have been filled in correctly, since the failing
  // matches won't have modified it).
  if (NumSuccessfulMatches == 1) {
    if (!MatchingInlineAsm && validateInstruction(Inst, Operands))
      return true;
    // Some instructions need post-processing to, for example, tweak which
    // encoding is selected. Loop on it while changes happen so the individual
    // transformations can chain off each other.
    if (!MatchingInlineAsm)
      while (processInstruction(Inst, Operands))
        ;
    Inst.setLoc(IDLoc);
    if (!MatchingInlineAsm)
      emitInstruction(Inst, Operands, Out);
    Opcode = Inst.getOpcode();
    return false;
  } else if (NumSuccessfulMatches > 1) {
    assert(UnsizedMemOp &&
           "multiple matches only possible with unsized memory operands");
    return Error(UnsizedMemOp->getStartLoc(),
                 "ambiguous operand size for instruction '" + Mnemonic + "\'",
                 UnsizedMemOp->getLocRange());
  }

  // ML64-BUG(imm32-sext) under /ml64-bugcompat: 'and rax, 0FFFFFFFFh' has the
  // immediate 0FFFFFFFFh, which is -1 for the CPU. Otherwise it is an error.
  if (getParser().isParsingMasm() && is64BitMode() &&
      getTargetOptions().X86MasmBugCompat)
    for (const auto &Operand : drop_begin(Operands)) {
      auto &O = static_cast<X86Operand &>(*Operand);
      const auto *CE =
          O.isImm() ? dyn_cast<MCConstantExpr>(O.getImm()) : nullptr;
      // ML64-BUG(push-imm32): PUSH -80000001h is PUSH 7FFFFFFFh as well.
      const bool NegativeTruncated =
          CE && Mnemonic.equals_insensitive("push") &&
          CE->getValue() < INT32_MIN && CE->getValue() >= -int64_t(UINT32_MAX);
      if (CE && ((CE->getValue() > INT32_MAX && isUInt<32>(CE->getValue())) ||
                 NegativeTruncated)) {
        O.Imm.Val =
            MCConstantExpr::create(int32_t(CE->getValue()), getContext());
        return matchAndEmitIntelInstruction(IDLoc, Opcode, Inst, Operands, Out,
                                            ErrorInfo, MatchingInlineAsm);
      }
    }

  // (Outside 64-bit mode, a QWORD in memory is an operand of the wrong size.)
  const bool HasQword =
      !is64BitMode() && any_of(drop_begin(Operands), [](const auto &Operand) {
        const auto &O = static_cast<const X86Operand &>(*Operand);
        return O.isMem() && O.Mem.Size == 64;
      });
  if (getParser().isParsingMasm() && !Match.empty() &&
      all_of(Match, [&](unsigned M) {
        return M == Match_InvalidOperand ||
               (M == Match_MissingFeature && HasQword &&
                ErrorInfoMissingFeatures.test(Feature_In64BitModeBit));
      }))
    return Error(IDLoc, getMasmOperandError(Operands));

  // If one instruction matched as unsupported, report this as unsupported.
  if (llvm::count(Match, Match_Unsupported) == 1) {
    return Error(IDLoc, "unsupported instruction", EmptyRange,
                 MatchingInlineAsm);
  }

  // If one instruction matched with a missing feature, report this as a
  // missing feature.
  if (llvm::count(Match, Match_MissingFeature) == 1) {
    ErrorInfo = Match_MissingFeature;
    return ErrorMissingFeature(IDLoc, ErrorInfoMissingFeatures,
                               MatchingInlineAsm);
  }

  // If one instruction matched with an invalid operand, report this as an
  // operand failure.
  if (llvm::count(Match, Match_InvalidOperand) == 1) {
    return Error(IDLoc, "invalid operand for instruction", EmptyRange,
                 MatchingInlineAsm);
  }

  if (llvm::count(Match, Match_InvalidImmUnsignedi4) == 1) {
    SMLoc ErrorLoc = ((X86Operand &)*Operands[ErrorInfo]).getStartLoc();
    if (ErrorLoc == SMLoc())
      ErrorLoc = IDLoc;
    return Error(ErrorLoc, "immediate must be an integer in range [0, 15]",
                 EmptyRange, MatchingInlineAsm);
  }

  if (llvm::count(Match, Match_InvalidImmUnsignedi6) == 1) {
    SMLoc ErrorLoc = ((X86Operand &)*Operands[ErrorInfo]).getStartLoc();
    if (ErrorLoc == SMLoc())
      ErrorLoc = IDLoc;
    return Error(ErrorLoc, "immediate must be an integer in range [0, 63]",
                 EmptyRange, MatchingInlineAsm);
  }

  // If all of these were an outright failure, report it in a useless way.
  return Error(IDLoc, "unknown instruction mnemonic", EmptyRange,
               MatchingInlineAsm);
}

bool X86AsmParser::addMasmBroadcast(OperandVector &Operands) {
  const MCRegisterInfo &MRI = *getContext().getRegisterInfo();
  unsigned Index = 0, Element = 0, Full = 0;
  for (unsigned I = 1, E = Operands.size(); I != E; ++I) {
    const auto &O = static_cast<const X86Operand &>(*Operands[I]);
    const unsigned Bits = getMasmOperandBits(O, MRI);
    if (O.isMem()) {
      Index = I;
      Element = Bits;
    } else if (O.isReg() && Bits > Full && Bits >= 128) {
      Full = Bits;
    }
  }
  // The register may be narrower (VCVTPD2PS) or wider (VCVTPS2PD) than the
  // memory.
  if (Index && Full && (Element == 16 || Element == 32 || Element == 64)) {
    const SMLoc Loc = Operands[Index]->getStartLoc();
    for (const unsigned Count :
         {Full / Element, Full / Element * 2, Full / Element / 2}) {
      const char *Token = nullptr;
      switch (Count) {
      case 2:
        Token = "{1to2}";
        break;
      case 4:
        Token = "{1to4}";
        break;
      case 8:
        Token = "{1to8}";
        break;
      case 16:
        Token = "{1to16}";
        break;
      case 32:
        Token = "{1to32}";
        break;
      default:
        continue;
      }
      std::unique_ptr<MCParsedAsmOperand> TokenOp =
          X86Operand::CreateToken(Token, Loc);
      Operands.insert(Operands.begin() + Index + 1, std::move(TokenOp));
      MCInst Tried;
      uint64_t TriedInfo;
      FeatureBitset TriedFeatures;
      if (MatchInstruction(Operands, Tried, TriedInfo, TriedFeatures,
                           /*matchingInlineAsm=*/false,
                           isParsingIntelSyntax()) == Match_Success)
        return false;
      Operands.erase(Operands.begin() + Index + 1);
    }
  }
  return Error(Index ? Operands[Index]->getStartLoc()
                     : Operands[0]->getStartLoc(),
               "A2070:invalid instruction operands");
}

bool X86AsmParser::checkMasmOperands(SMLoc IDLoc, OperandVector &Operands) {
  const StringRef Mnemonic =
      static_cast<X86Operand &>(*Operands[0]).getToken();
  const unsigned Count = Operands.size() - 1;
  const char *const Invalid = "A2070:invalid instruction operands";
  const char *const BadSize = "A2024:invalid operand size for instruction";
  const char *const TooFew = "A2008:syntax error : in instruction";
  const char *const TooMany = "A2008:syntax error : ,";
  const MCRegisterInfo &MRI = *getContext().getRegisterInfo();
  auto Get = [&](unsigned I) -> X86Operand & {
    return static_cast<X86Operand &>(*Operands[I]);
  };
  auto IsNumber = [](const X86Operand &O) {
    return O.isImm() && isa<MCConstantExpr>(O.getImm());
  };

  // LOCK is of a memory operand that is written.
  if (MasmLock && Count && Get(1).isReg()) {
    if (Mnemonic != "xchg")
      return Error(IDLoc, Invalid);
    if (Count == 2 && Get(2).isReg())
      return Error(IDLoc,
                   "A2067:LOCK must be followed by a memory operation");
  }

  // Branches.
  const bool IsLoop = Mnemonic.starts_with("loop");
  const bool IsCall = Mnemonic == "call" || Mnemonic == "jmp";
  if (IsLoop || IsCall || Mnemonic.starts_with("j")) {
    if (Count > 1)
      return Error(IDLoc, TooMany);
    if (Count == 1 && IsNumber(Get(1)))
      return Error(IDLoc, "A2076:jump destination must specify a label");
    if (Count == 1 && Get(1).isReg()) {
      const bool IsSized =
          isMasmGPR(Get(1)) && getMasmOperandBits(Get(1), MRI) != 8;
      if (IsLoop)
        return Error(IDLoc, "A2076:jump destination must specify a label");
      if (!IsSized)
        return Error(IDLoc, "A2023:instruction operand must have size");
      if (!IsCall ||
          (is64BitMode() && getMasmOperandBits(Get(1), MRI) == 32))
        return Error(IDLoc, "A2077:instruction does not allow NEAR indirect "
                            "addressing");
    }
    if (Count == 1 && IsCall && Get(1).isMem()) {
      const unsigned Bits = getMasmOperandBits(Get(1), MRI);
      if (Bits == 8 || Bits >= 80 || (Bits == 64 && !is64BitMode()))
        return Error(IDLoc, BadSize);
    }
    return false;
  }

  // Forms that the tables have and ML.EXE does not.
  if ((Mnemonic == "lgdt" || Mnemonic == "lidt") && Count == 1 &&
      Get(1).isMem()) {
    const unsigned Bits = getMasmOperandBits(Get(1), MRI);
    if (!Bits)
      return Error(IDLoc, "A2023:instruction operand must have size");
    // (ML64.EXE takes any larger one for LGDT.)
    if (Bits != 48 && (Bits <= 64 || Mnemonic == "lidt" || !is64BitMode()))
      return Error(IDLoc, BadSize);
  }
  if (!is64BitMode() && Count >= 2 && Get(Count).isMem() &&
      getMasmOperandBits(Get(Count), MRI) == 64 &&
      (Mnemonic.ends_with("cvtsi2ss") || Mnemonic.ends_with("cvtsi2sd")))
    return Error(IDLoc, Invalid);
  if ((Mnemonic == "div" || Mnemonic == "idiv") && Count == 2)
    return Error(IDLoc, TooMany);
  if ((Mnemonic == "shld" || Mnemonic == "shrd") && Count == 2)
    return Error(IDLoc, TooFew);
  if ((Mnemonic == "fnstsw" || Mnemonic == "fstsw") && !Count)
    return Error(IDLoc, TooFew);
  if ((Mnemonic == "fcomi" || Mnemonic == "fcomip" || Mnemonic == "fucomi" ||
       Mnemonic == "fucomip") &&
      Count < 2)
    return Error(IDLoc, TooFew);
  if (StringSwitch<bool>(Mnemonic)
          .Cases({"shl", "shr", "sal", "sar"}, true)
          .Cases({"rol", "ror", "rcl", "rcr"}, true)
          .Default(false)) {
    if (Count == 1)
      return Error(IDLoc, TooFew);
    const unsigned Bits = getMasmOperandBits(Get(1), MRI);
    if (Count > 1 && Get(1).isMem() &&
        (Bits == 48 || Bits >= 80 || (Bits == 64 && !is64BitMode())))
      return Error(IDLoc, BadSize);
    if (Count > 1 && (Get(Count).isMem() ||
                      (Get(Count).isReg() && Get(Count).getReg() != X86::CL)))
      return Error(IDLoc, Invalid);
  }
  if (Mnemonic == "movbe" && Count == 2 && Get(1).isReg() && Get(2).isReg())
    return Error(IDLoc, Invalid);
  if (Mnemonic == "enter" && Count == 2 && IsNumber(Get(2)) &&
      !isUInt<8>(cast<MCConstantExpr>(Get(2).getImm())->getValue()))
    return Error(IDLoc, Invalid);
  // A scalar comparison needs the size of the memory.
  if ((Mnemonic == "cmpss" || Mnemonic == "cmpsd" || Mnemonic == "vcmpss" ||
       Mnemonic == "vcmpsd") &&
      Count >= 3 && Get(Count - 1).isMemUnsized())
    return Error(IDLoc, Invalid);
  return false;
}

bool X86AsmParser::omitRegisterFromClobberLists(MCRegister Reg) {
  return getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(Reg);
}

bool X86AsmParser::ParseDirective(AsmToken DirectiveID) {
  MCAsmParser &Parser = getParser();
  StringRef IDVal = DirectiveID.getIdentifier();
  if (IDVal.starts_with(".arch"))
    return parseDirectiveArch();
  if (IDVal.starts_with(".code"))
    return ParseDirectiveCode(IDVal, DirectiveID.getLoc());
  else if (IDVal.starts_with(".att_syntax")) {
    if (getLexer().isNot(AsmToken::EndOfStatement)) {
      if (Parser.getTok().getString() == "prefix")
        Parser.Lex();
      else if (Parser.getTok().getString() == "noprefix")
        return Error(DirectiveID.getLoc(), "'.att_syntax noprefix' is not "
                                           "supported: registers must have a "
                                           "'%' prefix in .att_syntax");
    }
    getParser().setAssemblerDialect(0);
    return false;
  } else if (IDVal.starts_with(".intel_syntax")) {
    getParser().setAssemblerDialect(1);
    if (getLexer().isNot(AsmToken::EndOfStatement)) {
      if (Parser.getTok().getString() == "noprefix")
        Parser.Lex();
      else if (Parser.getTok().getString() == "prefix")
        return Error(DirectiveID.getLoc(), "'.intel_syntax prefix' is not "
                                           "supported: registers must not have "
                                           "a '%' prefix in .intel_syntax");
    }
    return false;
  } else if (IDVal == ".nops")
    return parseDirectiveNops(DirectiveID.getLoc());
  else if (IDVal == ".even")
    return parseDirectiveEven(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_proc")
    return parseDirectiveFPOProc(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_setframe")
    return parseDirectiveFPOSetFrame(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_pushreg")
    return parseDirectiveFPOPushReg(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_stackalloc")
    return parseDirectiveFPOStackAlloc(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_stackalign")
    return parseDirectiveFPOStackAlign(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_endprologue")
    return parseDirectiveFPOEndPrologue(DirectiveID.getLoc());
  else if (IDVal == ".cv_fpo_endproc")
    return parseDirectiveFPOEndProc(DirectiveID.getLoc());
  else if (IDVal == ".seh_pushreg")
    return parseDirectiveSEHPushReg(DirectiveID.getLoc());
  else if (IDVal == ".seh_push2regs")
    return parseDirectiveSEHPush2Regs(DirectiveID.getLoc());
  else if (IDVal == ".seh_setframe")
    return parseDirectiveSEHSetFrame(DirectiveID.getLoc());
  else if (IDVal == ".seh_savereg")
    return parseDirectiveSEHSaveReg(DirectiveID.getLoc());
  else if (IDVal == ".seh_savexmm")
    return parseDirectiveSEHSaveXMM(DirectiveID.getLoc());
  else if (IDVal == ".seh_pushframe")
    return parseDirectiveSEHPushFrame(DirectiveID.getLoc());
  else if (Parser.isParsingMasm()) {
    if (StringSwitch<bool>(IDVal.lower())
            .Cases({".pushreg", ".push2reg", ".setframe", ".savereg"}, true)
            .Cases({".savexmm128", ".pushframe", ".popreg", ".pop2reg"}, true)
            .Cases({".unsetframe", ".restorereg", ".restorexmm128"}, true)
            .Case(".popframe", true)
            .Default(false))
      if (unsigned State = Parser.checkMasmUnwindContext(DirectiveID.getLoc()))
        return State == 2;
    // MASM prolog directives.
    if (IDVal.equals_insensitive(".pushreg")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHPushReg(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".push2reg")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHPush2Regs(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".setframe")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSetFrame(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".savereg")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSaveReg(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".savexmm128")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSaveXMM(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".pushframe")) {
      return ensureMasmPrologContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHPushFrame(DirectiveID.getLoc());
    }
    // MASM epilog directives
    if (IDVal.equals_insensitive(".popreg")) {
      return ensureMasmEpilogContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHPushReg(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".pop2reg")) {
      // .pop2reg args are in the order they are popped, so reverse them to get
      // the order they were pushed.
      return ensureMasmEpilogContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHPush2Regs(DirectiveID.getLoc(),
                                        /*SwapRegs=*/true);
    } else if (IDVal.equals_insensitive(".unsetframe")) {
      return ensureMasmEpilogContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSetFrame(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".restorereg")) {
      return ensureMasmEpilogContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSaveReg(DirectiveID.getLoc());
    } else if (IDVal.equals_insensitive(".restorexmm128")) {
      return ensureMasmEpilogContext(DirectiveID.getLoc()) ||
             parseDirectiveSEHSaveXMM(DirectiveID.getLoc());
    }
  }

  return true;
}

bool X86AsmParser::parseDirectiveArch() {
  // Ignore .arch for now.
  getParser().parseStringToEndOfStatement();
  return false;
}

/// parseDirectiveNops
///  ::= .nops size[, control]
bool X86AsmParser::parseDirectiveNops(SMLoc L) {
  int64_t NumBytes = 0, Control = 0;
  SMLoc NumBytesLoc, ControlLoc;
  const MCSubtargetInfo& STI = getSTI();
  NumBytesLoc = getTok().getLoc();
  if (getParser().checkForValidSection() ||
      getParser().parseAbsoluteExpression(NumBytes))
    return true;

  if (parseOptionalToken(AsmToken::Comma)) {
    ControlLoc = getTok().getLoc();
    if (getParser().parseAbsoluteExpression(Control))
      return true;
  }
  if (getParser().parseEOL())
    return true;

  if (NumBytes <= 0) {
    Error(NumBytesLoc, "'.nops' directive with non-positive size");
    return false;
  }

  if (Control < 0) {
    Error(ControlLoc, "'.nops' directive with negative NOP size");
    return false;
  }

  /// Emit nops
  getParser().getStreamer().emitNops(NumBytes, Control, L, STI);

  return false;
}

/// parseDirectiveEven
///  ::= .even
bool X86AsmParser::parseDirectiveEven(SMLoc L) {
  if (parseEOL())
    return false;

  const MCSection *Section = getStreamer().getCurrentSection().first;
  if (!Section) {
    getStreamer().initSections(getSTI());
    Section = getStreamer().getCurrentSection().first;
  }
  if (getContext().getAsmInfo().useCodeAlign(*Section))
    getStreamer().emitCodeAlignment(Align(2), getSTI(), 0);
  else
    getStreamer().emitValueToAlignment(Align(2), 0, 1, 0);
  return false;
}

/// ParseDirectiveCode
///  ::= .code16 | .code32 | .code64
bool X86AsmParser::ParseDirectiveCode(StringRef IDVal, SMLoc L) {
  MCAsmParser &Parser = getParser();
  Code16GCC = false;
  if (IDVal == ".code16") {
    Parser.Lex();
    if (!is16BitMode()) {
      SwitchMode(X86::Is16Bit);
      getTargetStreamer().emitCode16();
    }
  } else if (IDVal == ".code16gcc") {
    // .code16gcc parses as if in 32-bit mode, but emits code in 16-bit mode.
    Parser.Lex();
    Code16GCC = true;
    if (!is16BitMode()) {
      SwitchMode(X86::Is16Bit);
      getTargetStreamer().emitCode16();
    }
  } else if (IDVal == ".code32") {
    Parser.Lex();
    if (!is32BitMode()) {
      SwitchMode(X86::Is32Bit);
      getTargetStreamer().emitCode32();
    }
  } else if (IDVal == ".code64") {
    Parser.Lex();
    if (!is64BitMode()) {
      SwitchMode(X86::Is64Bit);
      getTargetStreamer().emitCode64();
    }
  } else {
    Error(L, "unknown directive " + IDVal);
    return false;
  }

  return false;
}

// .cv_fpo_proc foo
bool X86AsmParser::parseDirectiveFPOProc(SMLoc L) {
  MCAsmParser &Parser = getParser();
  StringRef ProcName;
  int64_t ParamsSize;
  if (Parser.parseIdentifier(ProcName))
    return Parser.TokError("expected symbol name");
  if (Parser.parseIntToken(ParamsSize, "expected parameter byte count"))
    return true;
  if (!isUIntN(32, ParamsSize))
    return Parser.TokError("parameters size out of range");
  if (parseEOL())
    return true;
  MCSymbol *ProcSym = getContext().getOrCreateSymbol(ProcName);
  return getTargetStreamer().emitFPOProc(ProcSym, ParamsSize, L);
}

// .cv_fpo_setframe ebp
bool X86AsmParser::parseDirectiveFPOSetFrame(SMLoc L) {
  MCRegister Reg;
  SMLoc DummyLoc;
  if (parseRegister(Reg, DummyLoc, DummyLoc) || parseEOL())
    return true;
  return getTargetStreamer().emitFPOSetFrame(Reg, L);
}

// .cv_fpo_pushreg ebx
bool X86AsmParser::parseDirectiveFPOPushReg(SMLoc L) {
  MCRegister Reg;
  SMLoc DummyLoc;
  if (parseRegister(Reg, DummyLoc, DummyLoc) || parseEOL())
    return true;
  return getTargetStreamer().emitFPOPushReg(Reg, L);
}

// .cv_fpo_stackalloc 20
bool X86AsmParser::parseDirectiveFPOStackAlloc(SMLoc L) {
  MCAsmParser &Parser = getParser();
  int64_t Offset;
  if (Parser.parseIntToken(Offset, "expected offset") || parseEOL())
    return true;
  return getTargetStreamer().emitFPOStackAlloc(Offset, L);
}

// .cv_fpo_stackalign 8
bool X86AsmParser::parseDirectiveFPOStackAlign(SMLoc L) {
  MCAsmParser &Parser = getParser();
  int64_t Offset;
  if (Parser.parseIntToken(Offset, "expected offset") || parseEOL())
    return true;
  return getTargetStreamer().emitFPOStackAlign(Offset, L);
}

// .cv_fpo_endprologue
bool X86AsmParser::parseDirectiveFPOEndPrologue(SMLoc L) {
  MCAsmParser &Parser = getParser();
  if (Parser.parseEOL())
    return true;
  return getTargetStreamer().emitFPOEndPrologue(L);
}

// .cv_fpo_endproc
bool X86AsmParser::parseDirectiveFPOEndProc(SMLoc L) {
  MCAsmParser &Parser = getParser();
  if (Parser.parseEOL())
    return true;
  return getTargetStreamer().emitFPOEndProc(L);
}

bool X86AsmParser::parseSEHRegisterNumber(unsigned RegClassID,
                                          MCRegister &RegNo) {
  SMLoc startLoc = getLexer().getLoc();
  const MCRegisterInfo *MRI = getContext().getRegisterInfo();

  // Try parsing the argument as a register first.
  if (getLexer().getTok().isNot(AsmToken::Integer)) {
    SMLoc endLoc;
    if (parseRegister(RegNo, startLoc, endLoc))
      return true;

    if (!getX86MCRegisterClass(RegClassID).contains(RegNo)) {
      return Error(startLoc,
                   "register is not supported for use with this directive");
    }
  } else {
    // Otherwise, an integer number matching the encoding of the desired
    // register may appear.
    int64_t EncodedReg;
    if (getParser().parseAbsoluteExpression(EncodedReg))
      return true;

    // The SEH register number is the same as the encoding register number. Map
    // from the encoding back to the LLVM register number.
    RegNo = MCRegister();
    for (MCPhysReg Reg : getX86MCRegisterClass(RegClassID)) {
      if (MRI->getEncodingValue(Reg) == EncodedReg) {
        RegNo = Reg;
        break;
      }
    }
    if (!RegNo) {
      return Error(startLoc,
                   "incorrect register number for use with this directive");
    }
  }

  return false;
}

bool X86AsmParser::parseDirectiveSEHPushReg(SMLoc Loc) {
  MCRegister Reg;
  if (parseSEHRegisterNumber(X86::GR64RegClassID, Reg))
    return true;

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  getStreamer().emitWinCFIPushReg(Reg, Loc);
  return false;
}

bool X86AsmParser::parseDirectiveSEHPush2Regs(SMLoc Loc, bool SwapRegs) {
  MCRegister Reg1;
  if (parseSEHRegisterNumber(X86::GR64RegClassID, Reg1))
    return true;

  if (getLexer().isNot(AsmToken::Comma))
    return TokError("expected comma between registers");
  getParser().Lex();

  MCRegister Reg2;
  if (parseSEHRegisterNumber(X86::GR64RegClassID, Reg2))
    return true;

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  // Swap regs to go from pop order to push order.
  if (SwapRegs)
    std::swap(Reg1, Reg2);
  getStreamer().emitWinCFIPush2Regs(Reg1, Reg2, Loc);
  return false;
}

bool X86AsmParser::parseDirectiveSEHSetFrame(SMLoc Loc) {
  MCRegister Reg;
  int64_t Off;
  if (parseSEHRegisterNumber(X86::GR64RegClassID, Reg))
    return true;
  if (getLexer().isNot(AsmToken::Comma))
    return TokError("you must specify a stack pointer offset");

  getParser().Lex();
  if (getParser().parseAbsoluteExpression(Off))
    return true;

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  getStreamer().emitWinCFISetFrame(Reg, Off, Loc);
  return false;
}

bool X86AsmParser::parseDirectiveSEHSaveReg(SMLoc Loc) {
  MCRegister Reg;
  int64_t Off;
  if (parseSEHRegisterNumber(X86::GR64RegClassID, Reg))
    return true;
  if (getLexer().isNot(AsmToken::Comma))
    return TokError("you must specify an offset on the stack");

  getParser().Lex();
  if (getParser().parseAbsoluteExpression(Off))
    return true;

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  getStreamer().emitWinCFISaveReg(Reg, Off, Loc);
  return false;
}

bool X86AsmParser::parseDirectiveSEHSaveXMM(SMLoc Loc) {
  MCRegister Reg;
  int64_t Off;
  if (parseSEHRegisterNumber(X86::VR128XRegClassID, Reg))
    return true;
  if (getLexer().isNot(AsmToken::Comma))
    return TokError("you must specify an offset on the stack");

  getParser().Lex();
  if (getParser().parseAbsoluteExpression(Off))
    return true;

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  getStreamer().emitWinCFISaveXMM(Reg, Off, Loc);
  return false;
}

bool X86AsmParser::ensureMasmPrologContext(SMLoc Loc) {
  if (getStreamer().isWinCFIPrologEnded()) {
    return Error(Loc, "prolog directive must be used inside a prolog");
  }
  return false;
}

bool X86AsmParser::ensureMasmEpilogContext(SMLoc Loc) {
  if (!getStreamer().isInEpilogCFI()) {
    return Error(Loc, "epilog directive must be used inside an epilog");
  }
  return false;
}

bool X86AsmParser::parseDirectiveSEHPushFrame(SMLoc Loc) {
  bool Code = false;
  StringRef CodeID;
  if (getLexer().is(AsmToken::At)) {
    SMLoc startLoc = getLexer().getLoc();
    getParser().Lex();
    if (!getParser().parseIdentifier(CodeID)) {
      if (CodeID != "code")
        return Error(startLoc, "expected @code");
      Code = true;
    }
  } else if (getParser().isParsingMasm() &&
             getLexer().is(AsmToken::Identifier) &&
             getTok().getString().equals_insensitive("code")) {
    getParser().Lex();
    Code = true;
  }

  if (getLexer().isNot(AsmToken::EndOfStatement))
    return TokError("expected end of directive");

  getParser().Lex();
  getStreamer().emitWinCFIPushFrame(Code, Loc);
  return false;
}

// Force static initialization.
extern "C" LLVM_C_ABI void LLVMInitializeX86AsmParser() {
  RegisterMCAsmParser<X86AsmParser> X(getTheX86_32Target());
  RegisterMCAsmParser<X86AsmParser> Y(getTheX86_64Target());
}

#define GET_MATCHER_IMPLEMENTATION
#define GET_MNEMONIC_CHECKER
#include "X86GenAsmMatcher.inc"

/// The operands of an entry without its mask, broadcast and rounding.
static unsigned countMasmOperands(const MatchEntry &Entry,
                                  MatchClassKind &First) {
  unsigned N = 0;
  First = InvalidMatchClass;
  for (unsigned I = 0; I < std::size(Entry.Classes); ++I) {
    const auto Kind = static_cast<MatchClassKind>(Entry.Classes[I]);
    if (Kind == InvalidMatchClass)
      break;
    if (Kind == MCK__123_) {
      I += 2;
      continue;
    }
    if (Kind <= MCK_LAST_TOKEN || Kind == MCK_AVX512RC)
      continue;
    if (!N++)
      First = Kind;
  }
  return N;
}

/// ML.EXE: a comma in brackets is the end of the operand if another one can
/// follow.
bool X86AsmParser::takesMoreMasmOperands() {
  const StringRef Name = MasmMnemonic;
  // (A far branch has two parts; the third operand of IMUL is optional.)
  if (Name == "call" || Name.starts_with("j"))
    return false;
  if (Name == "imul")
    return true;
  const FeatureBitset &Available = getAvailableFeatures();
  const auto Range = std::equal_range(
      std::begin(MatchTable1), std::end(MatchTable1), Name, LessOpcode());
  return any_of(make_range(Range.first, Range.second),
                [&](const MatchEntry &Entry) {
                  const FeatureBitset &Required =
                      FeatureBitsets[Entry.RequiredFeaturesIdx];
                  MatchClassKind First;
                  return (Available & Required) == Required &&
                         countMasmOperands(Entry, First) > MasmOperandIndex;
                });
}

std::string X86AsmParser::getMasmOperandError(const OperandVector &Operands) {
  const char *const Invalid = "A2070:invalid instruction operands";
  const char *const SameSize =
      "A2022:instruction operands must be the same size";
  const char *const BadSize = "A2024:invalid operand size for instruction";
  const char *const NoCoprocessor =
      "A2152:coprocessor register cannot be first operand";
  const StringRef Mnemonic =
      static_cast<X86Operand &>(*Operands[0]).getToken();
  const MCRegisterInfo &MRI = *getContext().getRegisterInfo();

  // The operands without those of a mask or a broadcast.
  SmallVector<X86Operand *, 6> Ops;
  for (unsigned I = 1; I < Operands.size(); ++I) {
    auto &O = static_cast<X86Operand &>(*Operands[I]);
    if (!O.isToken())
      Ops.push_back(&O);
    else if (O.getToken() == "{")
      I += 2;
  }
  const unsigned Count = Ops.size();

  // How many operands there can be, and what the first one is.
  unsigned Min = ~0U, Max = 0;
  SmallVector<MatchClassKind, 16> Firsts;
  const FeatureBitset &Available = getAvailableFeatures();
  StringRef Name = Mnemonic;
  applyMnemonicAliases(Name, Available, 1);
  const auto Range = std::equal_range(
      std::begin(MatchTable1), std::end(MatchTable1), Name, LessOpcode());
  for (const MatchEntry &Entry : make_range(Range.first, Range.second)) {
    const FeatureBitset &Required = FeatureBitsets[Entry.RequiredFeaturesIdx];
    if ((Available & Required) != Required)
      continue;
    MatchClassKind First;
    const unsigned N = countMasmOperands(Entry, First);
    Min = std::min(Min, N);
    Max = std::max(Max, N);
    if (N == Count && N)
      Firsts.push_back(First);
  }
  if (Min > Max || !Count)
    return Min > Max || !Min || Mnemonic == "imul"
               ? Invalid
               : "A2008:syntax error : in instruction";

  // (RET, IRET and the x87 instructions: the first operand is wrong.)
  if (MasmMnemonic != Mnemonic && Mnemonic.starts_with("cmp") && Count != 3)
    return Count == 1 ? Invalid : NoCoprocessor;
  if (!Mnemonic.starts_with("ret")) {
    if (Count < Min)
      return "A2008:syntax error : in instruction";
    if (Count > Max)
      return StringSwitch<bool>(Mnemonic)
                     .Cases({"fadd", "faddp", "fcom", "fcomp"}, true)
                     .Cases({"fdiv", "fxch"}, true)
                     .Default(false)
                 ? NoCoprocessor
                 : "A2008:syntax error : ,";
  }

  auto IsFirst = [&](MCParsedAsmOperand &Op) {
    return any_of(Firsts, [&](MatchClassKind Kind) {
      return validateOperandClass(Op, Kind, getSTI()) == Match_Success ||
             validateTargetOperandClass(Op, Kind) == Match_Success;
    });
  };
  X86Operand &First = *Ops[0];
  const unsigned FirstBits = getMasmOperandBits(First, MRI);
  if (First.isImm()) {
    if (Mnemonic == "test")
      return Count == 2 && Ops[1]->isReg() ? SameSize : Invalid;
    const auto One = X86Operand::CreateImm(
        MCConstantExpr::create(1, getContext()), SMLoc(), SMLoc());
    if (!IsFirst(*One))
      return "A2001:immediate operand not allowed";
    return Invalid;
  }
  if (First.isReg() && Mnemonic != "in" && Mnemonic != "out" &&
      !IsFirst(First)) {
    const MCRegister Reg = First.getReg();
    if (isMasmGPR(First))
      return Mnemonic == "bswap" && FirstBits == 16 ? BadSize
             : FirstBits == 8
                 ? "A2149:byte register cannot be first operand"
                 : "A2150:word register cannot be first operand";
    if (getX86MCRegisterClass(X86::SEGMENT_REGRegClassID).contains(Reg))
      return Mnemonic == "push" || Mnemonic == "pop"
                 ? Invalid
                 : "A2040:segment register not allowed in context";
    if (getX86MCRegisterClass(X86::CONTROL_REGRegClassID).contains(Reg) ||
        getX86MCRegisterClass(X86::DEBUG_REGRegClassID).contains(Reg))
      return Invalid;
    // (Vectors of another size are not the first operand's fault.)
    if (Mnemonic.starts_with("cmp"))
      return BadSize;
    if (FirstBits < 128 &&
        !getX86MCRegisterClass(X86::VR64RegClassID).contains(Reg))
      return NoCoprocessor;
    for (const MCRegister Vector :
         {MCRegister(X86::MM0), MCRegister(X86::XMM0), MCRegister(X86::YMM0),
          MCRegister(X86::ZMM0)}) {
      const auto Other = X86Operand::CreateReg(Vector, SMLoc(), SMLoc());
      if (IsFirst(*Other))
        return Invalid;
    }
    return NoCoprocessor;
  }

  if (Count == 1) {
    if (!First.isMem())
      return Invalid;
    if (Mnemonic == "int" || Mnemonic.starts_with("ret"))
      return "A2000:memory operand not allowed in context";
    return StringSwitch<bool>(Mnemonic)
                   .Cases({"push", "pop", "fld", "fst", "fstp"}, true)
                   .Cases({"inc", "dec"}, !is64BitMode())
                   .Default(false)
               ? Invalid
               : BadSize;
  }

  const X86Operand &Second = *Ops[1];
  const unsigned SecondBits = getMasmOperandBits(Second, MRI);
  const bool Differ = FirstBits && SecondBits && FirstBits != SecondBits;
  if (Mnemonic == "movsxd")
    return BadSize;
  // The integer vector instructions without elements.
  if (Second.isMem() && Differ &&
      StringSwitch<bool>(Mnemonic)
          .Cases({"movdqa", "movdqu"}, true)
          .Cases({"pand", "pandn", "por", "pxor"}, true)
          .Default(false))
    return SameSize;
  // Two registers, none of a byte.
  if (isMasmGPR(First) && isMasmGPR(Second))
    return Differ && FirstBits != 8 && SecondBits != 8 &&
                   StringSwitch<bool>(Mnemonic)
                       .Cases({"in", "out", "movzx", "movsx"}, false)
                       .Default(true)
               ? SameSize
               : Invalid;
  // Memory and a register.
  if (Differ && ((isMasmGPR(First) && Second.isMem()) ||
                 (First.isMem() && isMasmGPR(Second)))) {
    if (StringSwitch<bool>(Mnemonic)
            .Cases({"mov", "add", "adc", "sub", "sbb"}, true)
            .Cases({"and", "or", "xor", "cmp", "test"}, true)
            .Cases({"xchg", "imul", "bsf", "bsr"}, true)
            .Cases({"popcnt", "lzcnt", "tzcnt"}, true)
            .Default(Mnemonic.starts_with("cmov")))
      return SameSize;
    if (First.isMem() && SecondBits != 8 &&
        StringSwitch<bool>(Mnemonic)
            .Cases({"bt", "bts", "btr", "btc"}, true)
            .Cases({"cmpxchg", "xadd", "shld", "shrd"}, true)
            .Default(false))
      return SameSize;
  }
  return Invalid;
}
