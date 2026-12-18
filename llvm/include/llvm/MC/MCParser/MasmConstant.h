//===- MasmConstant.h - Constant expressions of MASM ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The integers of MASM and its operators, for the expressions of directives
// (MasmParser) and of instruction operands (X86AsmParser).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCPARSER_MASMCONSTANT_H
#define LLVM_MC_MCPARSER_MASMCONSTANT_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>

namespace llvm {

class AsmToken;
class MCConstantExpr;
class MCContext;
class MCExpr;

/// ML.EXE and ML64.EXE compute with a sign and a magnitude of 64 bits:
/// 0FFFFFFFFFFFFFFFFh / 2 is 7FFFFFFFFFFFFFFFh, and -1 / 2 is 0. There is a
/// negative zero, which is less than zero.
struct MasmConstant {
  bool Negative = false;
  uint64_t Magnitude = 0;
  /// The size that an operator has given the operand, which no smaller operand
  /// takes: 1 for HIGH and LOW, 2 for HIGHWORD and LOWWORD of such an operand,
  /// 4 for HIGH32 and LOW32. Or Distance or Not.
  uint8_t SizeInBytes = 0;
  /// The size comes from the right operand of + or - only (5 + LOW 0, LOWWORD
  /// of a number): ML.EXE forgets it if the low 32 bits fit in a signed byte,
  /// and PUSH does not take it.
  bool Weak = false;
  enum : uint8_t {
    /// Computed from the difference of two labels. As an immediate it is never
    /// shortened to a byte, and ML.EXE does not check that it fits in 32 bits.
    Distance = 3,
    /// The result of NOT. ML.EXE does not check it as an operand.
    Not = 8
  };

  MasmConstant() = default;
  MasmConstant(bool Negative, uint64_t Magnitude)
      : Negative(Negative), Magnitude(Magnitude) {}
  LLVM_ABI static MasmConstant get(const MCConstantExpr &E);
  static MasmConstant get(int64_t Value) {
    return {Value < 0, Value < 0 ? -uint64_t(Value) : uint64_t(Value)};
  }
  LLVM_ABI const MCConstantExpr *createExpr(MCContext &Ctx,
                                            SMLoc Loc = SMLoc()) const;

  /// In two's complement, modulo 2^64.
  int64_t getValue() const { return Negative ? -Magnitude : Magnitude; }

  /// The smallest operand that takes it.
  unsigned getMinSize() const {
    return SizeInBytes == Distance || SizeInBytes == Not ? 0 : SizeInBytes;
  }
  /// 1, 2 or 4 if HIGH, LOW, HIGHWORD, LOWWORD, HIGH32 or LOW32 have typed it:
  /// a smaller operand is an error, a larger one takes its low bits.
  unsigned getType() const {
    return SizeInBytes == 1 || SizeInBytes == 2 || SizeInBytes == 4
               ? SizeInBytes
               : 0;
  }
  /// ML.EXE: a weak type is gone if the low 32 bits fit in a signed byte; the
  /// value is then taken modulo 2^32 by operands of 32 bits or less.
  bool losesWeakType() const {
    return Weak && getType() && int32_t(getValue()) >= -128 &&
           int32_t(getValue()) <= 127;
  }

  /// Whether 32 bits hold the value: the 32-bit ML.EXE accepts no others.
  bool fits32Bits() const {
    if (SizeInBytes == Distance)
      return true;
    const uint64_t Value = getValue();
    return Value <= UINT32_MAX || int64_t(Value) >> 31 == -1 ||
           (Negative && Magnitude <= UINT32_MAX);
  }
  /// Whether ML64.EXE writes it as a sign-extended 32-bit immediate.
  bool isSigned32BitImm() const {
    return Negative ? Magnitude && Magnitude <= uint64_t(1) << 31
                    : Magnitude <= INT32_MAX;
  }
};

enum class MasmOperator {
  None,
  // Binary operators.
  Or,
  Xor,
  And,
  Eq,
  Ne,
  Lt,
  Le,
  Gt,
  Ge,
  Add,
  Sub,
  Mul,
  Div,
  Mod,
  Shl,
  Shr,
  // Prefix operators.
  Not,
  Plus,
  Minus,
  High,
  Low,
  HighWord,
  LowWord,
  High32,
  Low32,
};

/// The operator with this name; the case does not matter.
LLVM_ABI MasmOperator getMasmOperator(StringRef Name);
/// The operator \p Tok stands for, its name included. (Most of the symbols are
/// an extension, ML.EXE has names for them only.)
LLVM_ABI MasmOperator getMasmBinaryOperator(const AsmToken &Tok);

inline bool isMasmPrefixOperator(MasmOperator Op) {
  return Op >= MasmOperator::Not;
}

/// Operators with a higher precedence bind tighter; at least 1. (Those of the
/// same precedence associate to the left.)
LLVM_ABI unsigned getMasmPrecedence(MasmOperator Op);

LLVM_ABI MasmConstant foldMasmPrefix(MasmOperator Op, MasmConstant Operand);

/// \returns false and sets \p ErrMsg if there is no result.
LLVM_ABI bool foldMasmBinary(MasmOperator Op, MasmConstant LHS,
                             MasmConstant RHS, MasmConstant &Res,
                             StringRef &ErrMsg);

/// The same for operands that have no value yet. \p Op must not be None.
LLVM_ABI const MCExpr *
createMasmPrefixExpr(MasmOperator Op, const MCExpr *Operand, MCContext &Ctx);
LLVM_ABI const MCExpr *createMasmBinaryExpr(MasmOperator Op, const MCExpr *LHS,
                                            const MCExpr *RHS, MCContext &Ctx);

} // end namespace llvm

#endif // LLVM_MC_MCPARSER_MASMCONSTANT_H
