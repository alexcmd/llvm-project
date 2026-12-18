//===- MasmConstant.cpp - Constant expressions of MASM --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCParser/MasmConstant.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCAsmMacro.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

MasmConstant MasmConstant::get(const MCConstantExpr &E) {
  const uint64_t Value = E.getValue();
  MasmConstant Res(E.isNegative(), E.isNegative() ? -Value : Value);
  Res.SizeInBytes = E.getSizeInBytes() & 15;
  Res.Weak = E.getSizeInBytes() & 16;
  return Res;
}

const MCConstantExpr *MasmConstant::createExpr(MCContext &Ctx,
                                               SMLoc Loc) const {
  return MCConstantExpr::createWithSign(getValue(), Negative, Ctx,
                                        SizeInBytes | (Weak ? 16 : 0), Loc);
}

MasmOperator llvm::getMasmOperator(StringRef Name) {
  return StringSwitch<MasmOperator>(Name)
      .CaseLower("or", MasmOperator::Or)
      .CaseLower("xor", MasmOperator::Xor)
      .CaseLower("and", MasmOperator::And)
      .CaseLower("eq", MasmOperator::Eq)
      .CaseLower("ne", MasmOperator::Ne)
      .CaseLower("lt", MasmOperator::Lt)
      .CaseLower("le", MasmOperator::Le)
      .CaseLower("gt", MasmOperator::Gt)
      .CaseLower("ge", MasmOperator::Ge)
      .CaseLower("mod", MasmOperator::Mod)
      .CaseLower("shl", MasmOperator::Shl)
      .CaseLower("shr", MasmOperator::Shr)
      .CaseLower("not", MasmOperator::Not)
      .CaseLower("high", MasmOperator::High)
      .CaseLower("low", MasmOperator::Low)
      .CaseLower("highword", MasmOperator::HighWord)
      .CaseLower("lowword", MasmOperator::LowWord)
      .CaseLower("high32", MasmOperator::High32)
      .CaseLower("low32", MasmOperator::Low32)
      .Default(MasmOperator::None);
}

MasmOperator llvm::getMasmBinaryOperator(const AsmToken &Tok) {
  switch (Tok.getKind()) {
  case AsmToken::Identifier: {
    const MasmOperator Op = getMasmOperator(Tok.getString());
    return isMasmPrefixOperator(Op) ? MasmOperator::None : Op;
  }
  case AsmToken::Plus:
    return MasmOperator::Add;
  case AsmToken::Minus:
    return MasmOperator::Sub;
  case AsmToken::Star:
    return MasmOperator::Mul;
  case AsmToken::Slash:
    return MasmOperator::Div;
  case AsmToken::Percent:
    return MasmOperator::Mod;
  case AsmToken::Pipe:
    return MasmOperator::Or;
  case AsmToken::Caret:
    return MasmOperator::Xor;
  case AsmToken::Amp:
    return MasmOperator::And;
  case AsmToken::LessLess:
    return MasmOperator::Shl;
  case AsmToken::GreaterGreater:
    return MasmOperator::Shr;
  case AsmToken::EqualEqual:
    return MasmOperator::Eq;
  case AsmToken::ExclaimEqual:
  case AsmToken::LessGreater:
    return MasmOperator::Ne;
  case AsmToken::Less:
    return MasmOperator::Lt;
  case AsmToken::LessEqual:
    return MasmOperator::Le;
  case AsmToken::Greater:
    return MasmOperator::Gt;
  case AsmToken::GreaterEqual:
    return MasmOperator::Ge;
  default:
    return MasmOperator::None;
  }
}

unsigned llvm::getMasmPrecedence(MasmOperator Op) {
  switch (Op) {
  case MasmOperator::None:
    break;
  case MasmOperator::Or:
  case MasmOperator::Xor:
    return 1;
  case MasmOperator::And:
    return 2;
  case MasmOperator::Not:
    return 3;
  case MasmOperator::Eq:
  case MasmOperator::Ne:
  case MasmOperator::Lt:
  case MasmOperator::Le:
  case MasmOperator::Gt:
  case MasmOperator::Ge:
    return 4;
  case MasmOperator::Add:
  case MasmOperator::Sub:
    return 5;
  case MasmOperator::Mul:
  case MasmOperator::Div:
  case MasmOperator::Mod:
  case MasmOperator::Shl:
  case MasmOperator::Shr:
    return 6;
  case MasmOperator::Plus:
  case MasmOperator::Minus:
    return 7;
  case MasmOperator::High:
  case MasmOperator::Low:
  case MasmOperator::HighWord:
  case MasmOperator::LowWord:
  case MasmOperator::High32:
  case MasmOperator::Low32:
    return 8;
  }
  llvm_unreachable("Not an operator");
}

MasmConstant llvm::foldMasmPrefix(MasmOperator Op, MasmConstant Operand) {
  const uint64_t Value = Operand.getValue();
  auto Sized = [&](uint64_t Magnitude, unsigned SizeInBytes) {
    MasmConstant Res(/*Negative=*/false, Magnitude);
    Res.SizeInBytes = Operand.SizeInBytes == MasmConstant::Distance &&
                              SizeInBytes == MasmConstant::Not
                          ? MasmConstant::Distance
                          : SizeInBytes;
    return Res;
  };
  switch (Op) {
  case MasmOperator::Plus:
    return Operand;
  case MasmOperator::Minus:
    Operand.Negative = !Operand.Negative;
    return Operand;
  case MasmOperator::HighWord:
  case MasmOperator::LowWord: {
    // WORD for an operand that has a type, a weak WORD for a number.
    MasmConstant Res = Sized(Op == MasmOperator::HighWord ? Value >> 16 & 0xFFFF
                                                          : Value & 0xFFFF,
                             2);
    if (Res.SizeInBytes == 2)
      Res.Weak = !Operand.getType() || Operand.Weak;
    return Res;
  }
  case MasmOperator::Not:
    // ML64.EXE negates ~Value once more if it comes from a negative number and
    // bit 31 is set: NOT -80000001h is 0FFFFFFFF80000000h.
    if (Operand.Negative && (~Value >> 31 & 1))
      return Sized(-~Value, MasmConstant::Not);
    return Sized(~Value, MasmConstant::Not);
  case MasmOperator::High:
    return Sized(Value >> 8 & 0xFF, 1);
  case MasmOperator::Low:
    return Sized(Value & 0xFF, 1);
  case MasmOperator::High32:
    return Sized(Value >> 32, 4);
  case MasmOperator::Low32:
    return Sized(Value & 0xFFFFFFFF, 4);
  default:
    llvm_unreachable("Not a prefix operator");
  }
}

static MasmConstant add(MasmConstant LHS, MasmConstant RHS) {
  MasmConstant Res;
  if (LHS.Negative == RHS.Negative) {
    Res = {LHS.Negative, LHS.Magnitude + RHS.Magnitude};
  } else {
    // The sign of the 64-bit difference decides which one is larger.
    const int64_t Difference = LHS.Magnitude - RHS.Magnitude;
    Res = Difference < 0 ? MasmConstant(RHS.Negative, -uint64_t(Difference))
                         : MasmConstant(LHS.Negative, Difference);
  }
  return Res.Magnitude ? Res : MasmConstant();
}

static bool foldBinary(MasmOperator Op, MasmConstant LHS, MasmConstant RHS,
                       MasmConstant &Res, StringRef &ErrMsg) {
  const uint64_t L = LHS.getValue(), R = RHS.getValue();
  const bool OtherSign = LHS.Negative != RHS.Negative;
  auto Less = [](MasmConstant A, MasmConstant B) {
    if (A.Negative != B.Negative)
      return A.Negative;
    return A.Negative ? B.Magnitude < A.Magnitude : A.Magnitude < B.Magnitude;
  };
  auto Bool = [](bool Value) { return MasmConstant(Value, Value); };
  switch (Op) {
  case MasmOperator::Or:
    Res = {false, L | R};
    return true;
  case MasmOperator::Xor:
    Res = {false, L ^ R};
    return true;
  case MasmOperator::And:
    Res = {false, L & R};
    return true;
  case MasmOperator::Eq:
    Res = Bool(L == R);
    return true;
  case MasmOperator::Ne:
    Res = Bool(L != R);
    return true;
  case MasmOperator::Lt:
    Res = Bool(Less(LHS, RHS));
    return true;
  case MasmOperator::Le:
    Res = Bool(!Less(RHS, LHS));
    return true;
  case MasmOperator::Gt:
    Res = Bool(Less(RHS, LHS));
    return true;
  case MasmOperator::Ge:
    Res = Bool(!Less(LHS, RHS));
    return true;
  case MasmOperator::Add:
    Res = add(LHS, RHS);
    return true;
  case MasmOperator::Sub:
    Res = add(LHS, {!RHS.Negative, RHS.Magnitude});
    return true;
  case MasmOperator::Mul:
    Res = {OtherSign, LHS.Magnitude * RHS.Magnitude};
    return true;
  case MasmOperator::Div:
  case MasmOperator::Mod:
    if (!RHS.Magnitude) {
      ErrMsg = "division by zero";
      return false;
    }
    Res = {OtherSign, Op == MasmOperator::Div ? LHS.Magnitude / RHS.Magnitude
                                              : LHS.Magnitude % RHS.Magnitude};
    return true;
  case MasmOperator::Shl:
  case MasmOperator::Shr:
    if (RHS.Negative) {
      ErrMsg = "shift count is negative";
      return false;
    }
    // A count of 64 leaves the value unchanged.
    if (RHS.Magnitude >= 64)
      Res = {false, RHS.Magnitude == 64 ? L : 0};
    else
      Res = {false,
             Op == MasmOperator::Shl ? L << RHS.Magnitude : L >> RHS.Magnitude};
    return true;
  default:
    llvm_unreachable("Not a binary operator");
  }
}

bool llvm::foldMasmBinary(MasmOperator Op, MasmConstant LHS, MasmConstant RHS,
                          MasmConstant &Res, StringRef &ErrMsg) {
  if (!foldBinary(Op, LHS, RHS, Res, ErrMsg))
    return false;
  // The left operand gives the size; only a distance and NOT get through the
  // operators other than + and -.
  if (getMasmPrecedence(Op) == getMasmPrecedence(MasmOperator::Eq))
    Res.SizeInBytes = 0;
  else if (LHS.SizeInBytes == MasmConstant::Distance ||
           RHS.SizeInBytes == MasmConstant::Distance)
    Res.SizeInBytes = MasmConstant::Distance;
  else if ((Op == MasmOperator::Add || Op == MasmOperator::Sub) &&
           RHS.getType()) {
    // ML.EXE: the type of the right operand; weak unless the left one has a
    // type of its own (LOW 0 + LOWWORD 0 is a WORD, 100h + LOW 0 a weak BYTE).
    Res.SizeInBytes = RHS.SizeInBytes;
    Res.Weak = !LHS.getType() || LHS.Weak;
  } else if (Op == MasmOperator::Add || Op == MasmOperator::Sub ||
             LHS.SizeInBytes == MasmConstant::Not) {
    Res.SizeInBytes = LHS.SizeInBytes;
    Res.Weak = LHS.Weak;
  } else
    Res.SizeInBytes = 0;
  return true;
}

const MCExpr *llvm::createMasmPrefixExpr(MasmOperator Op, const MCExpr *Operand,
                                         MCContext &Ctx) {
  auto Bits = [&](unsigned Shift, uint64_t Mask) {
    if (Shift)
      Operand = MCBinaryExpr::createLShr(
          Operand, MCConstantExpr::create(Shift, Ctx), Ctx);
    return MCBinaryExpr::createAnd(Operand, MCConstantExpr::create(Mask, Ctx),
                                   Ctx);
  };
  switch (Op) {
  case MasmOperator::Plus:
    return Operand;
  case MasmOperator::Minus:
    return MCUnaryExpr::createMinus(Operand, Ctx);
  case MasmOperator::Not:
    return MCUnaryExpr::createNot(Operand, Ctx);
  case MasmOperator::High:
    return Bits(8, 0xFF);
  case MasmOperator::Low:
    return Bits(0, 0xFF);
  case MasmOperator::HighWord:
    return Bits(16, 0xFFFF);
  case MasmOperator::LowWord:
    return Bits(0, 0xFFFF);
  case MasmOperator::High32:
    return Bits(32, 0xFFFFFFFF);
  case MasmOperator::Low32:
    return Bits(0, 0xFFFFFFFF);
  default:
    llvm_unreachable("Not a prefix operator");
  }
}

const MCExpr *llvm::createMasmBinaryExpr(MasmOperator Op, const MCExpr *LHS,
                                         const MCExpr *RHS, MCContext &Ctx) {
  auto Opcode = [&] {
    switch (Op) {
    case MasmOperator::Or:
      return MCBinaryExpr::Or;
    case MasmOperator::Xor:
      return MCBinaryExpr::Xor;
    case MasmOperator::And:
      return MCBinaryExpr::And;
    case MasmOperator::Eq:
      return MCBinaryExpr::EQ;
    case MasmOperator::Ne:
      return MCBinaryExpr::NE;
    case MasmOperator::Lt:
      return MCBinaryExpr::LT;
    case MasmOperator::Le:
      return MCBinaryExpr::LTE;
    case MasmOperator::Gt:
      return MCBinaryExpr::GT;
    case MasmOperator::Ge:
      return MCBinaryExpr::GTE;
    case MasmOperator::Add:
      return MCBinaryExpr::Add;
    case MasmOperator::Sub:
      return MCBinaryExpr::Sub;
    case MasmOperator::Mul:
      return MCBinaryExpr::Mul;
    case MasmOperator::Div:
      return MCBinaryExpr::Div;
    case MasmOperator::Mod:
      return MCBinaryExpr::Mod;
    case MasmOperator::Shl:
      return MCBinaryExpr::Shl;
    case MasmOperator::Shr:
      return MCBinaryExpr::LShr;
    default:
      llvm_unreachable("Not a binary operator");
    }
  }();
  return MCBinaryExpr::create(Opcode, LHS, RHS, Ctx);
}
