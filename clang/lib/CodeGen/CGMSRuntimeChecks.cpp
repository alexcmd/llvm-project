//===--- CGMSRuntimeChecks.cpp - Run-time checks of cl /RTC ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-RTC: cl /RTCs /RTCu /RTCc and #pragma runtime_checks, x64 only.
//
// The checks of conversions (/RTCc) are calls of _RTC_Check_<n>_to_<m>, emitted
// here. For the checks of the stack frame (/RTCs) and of uninitialized
// variables (/RTCu) this file only marks what the IR does not say:
//
//   - a function gets the attribute "msvc-rtc" with the letters of its checks;
//   - the alloca of a named local variable gets !msvc.rtc.var, that of an
//     _alloca !msvc.rtc.alloca;
//   - a read of a variable that cl checks is announced by an llvm.fake.use of
//     its alloca with !msvc.rtc.use, and the load itself is marked with
//     !msvc.rtc.read. A load without the mark counts as an assignment of the
//     variable, so a form of read not known here can only lose a report;
//   - a place where the address of a variable is taken (cl counts that as an
//     assignment) is an llvm.fake.use with !msvc.rtc.addr;
//   - the entry of a block with variables, where cl forgets their assignments,
//     is an llvm.fake.use with !msvc.rtc.scope.
//
// llvm::MSVCRuntimeChecksPass, the first pass of the pipeline, turns the marks
// into the checks and removes them. All rules below are observed behaviour of
// cl 14.51 (19.51).
//
//===----------------------------------------------------------------------===//

#include "CodeGenFunction.h"
#include "CodeGenModule.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Metadata.h"

using namespace clang;
using namespace CodeGen;

/// The checks of a function: those of the command line without the ones that
/// #pragma runtime_checks turned off at its definition.
unsigned CodeGenModule::getMSRuntimeChecks(const Decl *D) const {
  unsigned Kinds = getLangOpts().MSRuntimeChecks;
  const llvm::Triple &T = getTriple();
  if (!Kinds || !T.isWindowsMSVCEnvironment() ||
      T.getArch() != llvm::Triple::x86_64)
    return 0;
  // cl: /fsanitize=address does without the checks of the stack frame.
  if (getLangOpts().Sanitize.has(SanitizerKind::Address))
    Kinds &= ~LangOptions::MSRTC_Stack;
  while (const auto *FD = dyn_cast_or_null<FunctionDecl>(D)) {
    // The functions of the intrinsic headers are no functions for cl.
    if (FD->hasAttr<AlwaysInlineAttr>() && FD->hasAttr<NoDebugAttr>())
      return 0;
    if (FD->hasAttr<NakedAttr>())
      return 0;
    if (const auto *A = FD->getAttr<MSRuntimeChecksOffAttr>())
      Kinds &= ~A->getKinds();
    // A lambda goes with the function around it.
    const auto *MD = dyn_cast<CXXMethodDecl>(FD);
    if (!MD || !MD->getParent()->isLambda())
      break;
    D = dyn_cast<FunctionDecl>(MD->getParent()->getDeclContext());
  }
  return Kinds;
}

void CodeGenFunction::SetMSRTCAttributes() {
  if (!MSRuntimeChecks)
    return;
  SmallString<3> Letters;
  if (MSRuntimeChecks & LangOptions::MSRTC_Stack)
    Letters += 's';
  if (MSRuntimeChecks & LangOptions::MSRTC_Uninit)
    Letters += 'u';
  if (MSRuntimeChecks & LangOptions::MSRTC_Conversion)
    Letters += 'c';
  CurFn->addFnAttr("msvc-rtc", Letters);
}

//===----------------------------------------------------------------------===//
// /RTCc
//===----------------------------------------------------------------------===//

/// The size in bytes of an integer type whose conversions cl checks, 0 for
/// another type.
static unsigned getMSRTCIntegerSize(const ASTContext &Ctx, QualType T) {
  if (!T->isIntegralOrEnumerationType() || T->isBitIntType() ||
      T->isBooleanType())
    return 0;
  uint64_t Size = Ctx.getTypeSizeInChars(T).getQuantity();
  return Size == 1 || Size == 2 || Size == 4 || Size == 8 ? Size : 0;
}

/// Convert \p V to the smaller integer type \p DstTy with the check of cl.
/// Returns null when cl does not check the conversion.
llvm::Value *CodeGenFunction::EmitMSRTCConversion(llvm::Value *V,
                                                  QualType SrcTy,
                                                  QualType DstTy) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Conversion) ||
      isa<llvm::Constant>(V))
    return nullptr;
  unsigned Dst = getMSRTCIntegerSize(getContext(), DstTy);
  unsigned Src =
      SrcTy->isPointerType()
          ? getContext().getTypeSizeInChars(SrcTy).getQuantity()
          : getMSRTCIntegerSize(getContext(), SrcTy);
  if (!Dst || !Src || Src <= Dst)
    return nullptr;
  auto *SrcLLVMTy = llvm::IntegerType::get(getLLVMContext(), Src * 8);
  auto *DstLLVMTy = llvm::IntegerType::get(getLLVMContext(), Dst * 8);
  if (ConvertType(DstTy) != DstLLVMTy)
    return nullptr;
  if (V->getType()->isPointerTy())
    V = Builder.CreatePtrToInt(V, SrcLLVMTy);
  if (V->getType() != SrcLLVMTy)
    return nullptr;
  llvm::FunctionCallee Fn = CGM.CreateRuntimeFunction(
      llvm::FunctionType::get(DstLLVMTy, {SrcLLVMTy}, false),
      ("_RTC_Check_" + Twine(Src) + "_to_" + Twine(Dst)).str());
  return EmitNounwindRuntimeCall(Fn, V, "conv");
}

/// The operand whose value cl converts for the integral cast \p CE: directly
/// nested conversions are one, but no conversion to a smaller type is looked
/// through below one to a larger type.
const Expr *CodeGenFunction::getMSRTCConversionSource(const CastExpr *CE) {
  const ASTContext &Ctx = getContext();
  const Expr *Src = CE->getSubExpr();
  // A conversion to a larger type needs the value of the smaller one.
  bool Widened =
      Ctx.getTypeSize(Src->getType()) < Ctx.getTypeSize(CE->getType());
  while (const auto *Inner = dyn_cast<CastExpr>(Src->IgnoreParens())) {
    const Expr *Sub = Inner->getSubExpr();
    if (Inner->getCastKind() == CK_NoOp && Inner->isPRValue() &&
        Sub->isPRValue()) {
      Src = Sub;
      continue;
    }
    if (Inner->getCastKind() != CK_IntegralCast &&
        Inner->getCastKind() != CK_PointerToIntegral)
      break;
    if (!Sub->getType()->isPointerType() &&
        (!Sub->getType()->isIntegralOrEnumerationType() ||
         Sub->getType()->isBitIntType()))
      break;
    uint64_t From = Ctx.getTypeSize(Sub->getType());
    uint64_t To = Ctx.getTypeSize(Inner->getType());
    if (From > To && Widened)
      break;
    if (From < To)
      Widened = true;
    Src = Sub;
  }
  return Src;
}

//===----------------------------------------------------------------------===//
// Marks for /RTCs and /RTCu
//===----------------------------------------------------------------------===//

/// Whether every member and base of \p RD is an empty record, or a record that is one.
static bool isMSRTCEmptyContent(const ASTContext &Ctx,
                                const CXXRecordDecl *RD) {
  for (const FieldDecl *FD : RD->fields()) {
    if (FD->isBitField())
      return false;
    QualType T = FD->getType();
    while (const auto *AT = Ctx.getAsArrayType(T))
      T = AT->getElementType();
    const auto *Sub = T->getAsCXXRecordDecl();
    if (!Sub || !(Sub->isEmpty() || isMSRTCEmptyContent(Ctx, Sub)))
      return false;
  }
  for (const CXXBaseSpecifier &B : RD->bases())
    if (!B.getType()->getAsCXXRecordDecl() ||
        !(B.getType()->getAsCXXRecordDecl()->isEmpty() ||
          isMSRTCEmptyContent(Ctx, B.getType()->getAsCXXRecordDecl())))
      return false;
  return true;
}

/// Whether cl 14.51 may check the reads of \p VD. A record of one byte whose members are empty records, at any depth, is not a variable for /RTCu (a closure of empty captures, struct W { E e; }); a larger one is (H { hash h; less l; }, W { E e[2]; }).
static bool isMSRTCUninitCandidate(const ASTContext &Ctx, const VarDecl *VD) {
  if (isa<ParmVarDecl, ImplicitParamDecl>(VD) || !VD->hasLocalStorage() ||
      VD->isImplicit() || VD->isExceptionVariable() || !VD->getIdentifier())
    return false;
  QualType T = VD->getType();
  if (T->isDependentType() || T->isReferenceType() || T->isArrayType() ||
      !T->isConstantSizeType() || T->isSizelessType())
    return false;
  if (const auto *RD = T->getAsCXXRecordDecl())
    return !(RD->isEmpty() || (Ctx.getTypeSizeInChars(T).getQuantity() == 1 &&
                               isMSRTCEmptyContent(Ctx, RD)));
  return true;
}

using MemberPath = SmallVector<const FieldDecl *, 4>;

/// The local variable that a read of the glvalue \p E reads for cl, with the
/// members between them, or null for a form that is not (known to be) checked.
static const DeclRefExpr *getMSRTCReadVariable(const Expr *E,
                                               MemberPath *Path = nullptr) {
  while (true) {
    E = E->IgnoreParens();
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      if (!isa<VarDecl>(DRE->getDecl()) ||
          DRE->refersToEnclosingVariableOrCapture())
        return nullptr;
      return DRE;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      if (UO->getOpcode() != UO_Deref)
        return nullptr;
      const auto *Addr =
          dyn_cast<UnaryOperator>(UO->getSubExpr()->IgnoreParens());
      if (!Addr || Addr->getOpcode() != UO_AddrOf)
        return nullptr;
      E = Addr->getSubExpr();
      continue;
    }
    if (const auto *CE = dyn_cast<CastExpr>(E)) {
      if (!CE->isGLValue() || !CE->getSubExpr()->isGLValue())
        return nullptr;
      switch (CE->getCastKind()) {
      case CK_NoOp:
      case CK_LValueBitCast:
      case CK_DerivedToBase:
      case CK_UncheckedDerivedToBase:
        E = CE->getSubExpr();
        continue;
      default:
        return nullptr;
      }
    }
    if (const auto *ME = dyn_cast<MemberExpr>(E)) {
      const auto *FD = dyn_cast<FieldDecl>(ME->getMemberDecl());
      if (!FD || FD->getType()->isReferenceType())
        return nullptr;
      if (Path)
        Path->push_back(FD);
      E = ME->getBase();
      if (!ME->isArrow())
        continue;
      const auto *Addr = dyn_cast<UnaryOperator>(E->IgnoreParens());
      if (!Addr || Addr->getOpcode() != UO_AddrOf)
        return nullptr;
      E = Addr->getSubExpr();
      continue;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      if (BO->getOpcode() != BO_Comma)
        return nullptr;
      E = BO->getRHS();
      continue;
    }
    return nullptr;
  }
}

static llvm::CallInst *emitMSRTCMark(CodeGenFunction &CGF, llvm::Value *Arg,
                                     StringRef Kind, llvm::MDNode *Node);

/// Mark the storage \p Addr of the variable \p D for the pass.
void CodeGenFunction::MarkMSRTCVariable(const VarDecl &D, llvm::Value *Addr) {
  if (!(MSRuntimeChecks &
        (LangOptions::MSRTC_Stack | LangOptions::MSRTC_Uninit)))
    return;
  std::string Name = D.getIdentifier()
                         ? D.getName().str()
                         : "$S" + llvm::utostr(++CGM.NumMSRTCUnnamedVariables);
  if (isa<llvm::Argument>(Addr)) {
    // CL-RTC: a variable built in the return slot (NRVO) is one for cl as well; only /RTCu can reach it.
    if ((MSRuntimeChecks & LangOptions::MSRTC_Uninit) &&
        !D.isImplicit() && isMSRTCUninitCandidate(getContext(), &D)) {
      llvm::LLVMContext &Ctx = getLLVMContext();
      llvm::Metadata *Ops[] = {
          llvm::MDString::get(Ctx, Name),
          MSRTCScopes.lookup(&D),
          llvm::ConstantAsMetadata::get(Builder.getInt64(
              getContext().getTypeSizeInChars(D.getType()).getQuantity()))};
      emitMSRTCMark(*this, Addr, "msvc.rtc.sret",
                    llvm::MDNode::get(Ctx, Ops));
    }
    return;
  }
  auto *AI = dyn_cast<llvm::AllocaInst>(Addr);
  // The variable of an anonymous union is implicit as well, and cl checks it.
  if (!AI || !AI->isStaticAlloca() || (D.isImplicit() && D.getIdentifier()))
    return;
  // Bits of llvm::MSVCRuntimeChecksPass.
  enum { Aggregate = 1, Uninit = 2, Catch = 4 };
  unsigned Flags = 0;
  if (D.getType()->isRecordType() || D.getType()->isArrayType())
    Flags |= Aggregate;
  if ((MSRuntimeChecks & LangOptions::MSRTC_Uninit) &&
      isMSRTCUninitCandidate(getContext(), &D))
    Flags |= Uninit;
  if (D.isExceptionVariable())
    Flags |= Catch;
  // Two variables in the return slot: a report could name the wrong one.
  if (AI->hasMetadata("msvc.rtc.var"))
    Flags &= ~Uninit;
  llvm::LLVMContext &Ctx = getLLVMContext();
  llvm::Metadata *Ops[] = {
      llvm::MDString::get(Ctx, Name),
      llvm::ConstantAsMetadata::get(Builder.getInt32(Flags)),
      MSRTCScopes.lookup(&D)};
  AI->setMetadata("msvc.rtc.var", llvm::MDNode::get(Ctx, Ops));
}

static llvm::CallInst *emitMSRTCMark(CodeGenFunction &CGF, llvm::Value *Arg,
                                     StringRef Kind, llvm::MDNode *Node) {
  llvm::CallInst *C =
      CGF.Builder.CreateCall(CGF.CGM.getLLVMFakeUseFn(), {Arg});
  C->setMetadata(Kind,
                 Node ? Node : llvm::MDNode::get(CGF.getLLVMContext(), {}));
  return C;
}

/// Announce the entry of the block \p S (or of the statement of a for-init) to
/// the pass: cl marks the variables of the block as not assigned there, not at
/// their declarations. A block that is never entered (\p NeverEntered, the body
/// of a switch) gives its variables a scope without an entry: cl never reports them.
void CodeGenFunction::EmitMSRTCScope(const Stmt *S, bool NeverEntered) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || !S)
    return;
  llvm::MDNode *Scope = nullptr;
  auto Add = [&](const Stmt *Sub) {
    while (Sub) {
      if (const auto *L = dyn_cast<LabelStmt>(Sub))
        Sub = L->getSubStmt();
      else if (const auto *C = dyn_cast<SwitchCase>(Sub))
        Sub = C->getSubStmt();
      else if (const auto *A = dyn_cast<AttributedStmt>(Sub))
        Sub = A->getSubStmt();
      else
        break;
    }
    const auto *DS = dyn_cast_or_null<DeclStmt>(Sub);
    if (!DS)
      return;
    for (const Decl *D : DS->decls()) {
      const auto *VD = dyn_cast<VarDecl>(D);
      if (!VD || !isMSRTCUninitCandidate(getContext(), VD) ||
          MSRTCScopes.count(VD))
        continue;
      if (!Scope)
        Scope = llvm::MDNode::getDistinct(getLLVMContext(), {});
      MSRTCScopes[VD] = Scope;
    }
  };
  if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
    for (const Stmt *Sub : CS->body())
      Add(Sub);
  } else {
    Add(S);
  }
  // Without an insertion point, or in a switch body, the entry is never executed: the pass leaves those variables alone.
  if (Scope && HaveInsertPoint() && !NeverEntered)
    emitMSRTCMark(*this, Builder.getInt32(0), "msvc.rtc.scope", Scope);
}

llvm::Instruction *CodeGenFunction::EmitMSRTCReadOf(const VarDecl *VD) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || !HaveInsertPoint() ||
      !isMSRTCUninitCandidate(getContext(), VD))
    return nullptr;
  auto It = LocalDeclMap.find(VD);
  if (It == LocalDeclMap.end() || !It->second.isValid())
    return nullptr;
  llvm::Value *Ptr = It->second.emitRawPointer(*this);
  auto *II = dyn_cast<llvm::IntrinsicInst>(Ptr);
  if (!isa<llvm::AllocaInst, llvm::Argument>(Ptr) &&
      !(II && II->getIntrinsicID() == llvm::Intrinsic::localrecover))
    return nullptr;
  return emitMSRTCMark(*this, Ptr, "msvc.rtc.use", nullptr);
}

/// Announce that the variable \p VD, built in the return slot, is read as a whole here (\p Size bytes): the pass sees no load for it.
void CodeGenFunction::EmitMSRTCAggregateReadOf(const VarDecl *VD) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || !HaveInsertPoint())
    return;
  auto It = LocalDeclMap.find(VD);
  if (It == LocalDeclMap.end() || !It->second.isValid())
    return;
  llvm::Value *Ptr = It->second.emitRawPointer(*this);
  if (!isa<llvm::Argument>(Ptr) || !isMSRTCUninitCandidate(getContext(), VD))
    return;
  llvm::LLVMContext &Ctx = getLLVMContext();
  llvm::Metadata *Size[] = {llvm::ConstantAsMetadata::get(Builder.getInt64(
      getContext().getTypeSizeInChars(VD->getType()).getQuantity()))};
  emitMSRTCMark(*this, Ptr, "msvc.rtc.read", llvm::MDNode::get(Ctx, Size));
}

/// Announce a read of the glvalue \p E, whose address has been emitted. Returns
/// null when cl does not check it; otherwise the instructions of the read are
/// to be marked with MarkMSRTCRead.
llvm::Instruction *CodeGenFunction::EmitMSRTCRead(const Expr *E) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || MSRTCSuppressReads)
    return nullptr;
  const DeclRefExpr *DRE = getMSRTCReadVariable(E);
  if (!DRE || MSRTCExemptReads.count(DRE))
    return nullptr;
  return EmitMSRTCReadOf(cast<VarDecl>(DRE->getDecl()));
}

/// The conditional operator that a read of \p E reads through, or null.
const Expr *CodeGenFunction::getMSRTCConditionalRead(const Expr *E) const {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || MSRTCSuppressReads)
    return nullptr;
  E = E->IgnoreParenNoopCasts(getContext());
  return isa<ConditionalOperator>(E) && E->isGLValue() ? E : nullptr;
}

/// Mark the load that \p V comes from as an announced read.
void CodeGenFunction::MarkMSRTCRead(llvm::Value *V) {
  // Bit-fields are shifted and masked, bool is truncated.
  for (unsigned I = 0; I != 8; ++I) {
    auto *Inst = dyn_cast<llvm::Instruction>(V);
    if (!Inst)
      return;
    if (isa<llvm::LoadInst>(Inst)) {
      Inst->setMetadata("msvc.rtc.read",
                        llvm::MDNode::get(getLLVMContext(), {}));
      return;
    }
    if (Inst->getNumOperands() == 0)
      return;
    V = Inst->getOperand(0);
  }
}

/// Mark the copies emitted after \p Read as reads of a record of \p Size bytes: cl 14.51 reports such a read only when nothing in the record is assigned.
void CodeGenFunction::MarkMSRTCAggregateRead(llvm::Instruction *Read,
                                             uint64_t Size) {
  if (!Read || !HaveInsertPoint() ||
      Builder.GetInsertBlock() != Read->getParent())
    return;
  llvm::Metadata *Len[] = {
      llvm::ConstantAsMetadata::get(Builder.getInt64(Size))};
  llvm::MDNode *Node = llvm::MDNode::get(getLLVMContext(), Len);
  for (auto I = std::next(Read->getIterator()), E = Builder.GetInsertPoint();
       I != E && I != Read->getParent()->end(); ++I)
    if (isa<llvm::LoadInst, llvm::MemTransferInst>(*I))
      I->setMetadata("msvc.rtc.read", Node);
}

/// Announce that the address \p V is taken: for cl the variable is assigned
/// from here on, and it belongs to the checked ones of the stack frame.
void CodeGenFunction::EmitMSRTCAddressTaken(llvm::Value *V) {
  if (!(MSRuntimeChecks &
        (LangOptions::MSRTC_Stack | LangOptions::MSRTC_Uninit)) ||
      !HaveInsertPoint() || !V->getType()->isPointerTy())
    return;
  llvm::Value *Obj = llvm::getUnderlyingObject(V);
  if (auto *AI = dyn_cast<llvm::AllocaInst>(Obj)) {
    if (!AI->hasMetadata("msvc.rtc.var"))
      return;
  } else {
    auto *II = dyn_cast<llvm::IntrinsicInst>(Obj);
    if (!II || II->getIntrinsicID() != llvm::Intrinsic::localrecover)
      return;
  }
  emitMSRTCMark(*this, Obj, "msvc.rtc.addr", nullptr);
}

//===----------------------------------------------------------------------===//
// Reads in x = x | y
//===----------------------------------------------------------------------===//

namespace {
/// cl does not check the reads of x in an assignment to x where they are
/// operands, at any depth, of |, & or ^ (x |= 1, x = (x & ~3) | y,
/// x = f(x | 1)), except below a comparison or a logical operator. A store to a
/// bit-field is such an assignment of its own. This finds these reads.
class ExemptReadFinder {
  const VarDecl *VD;
  const MemberPath &Path;
  bool AnyMember;
  llvm::SmallPtrSetImpl<const DeclRefExpr *> &Exempt;

  static bool inUnion(const MemberPath &P) {
    return llvm::any_of(P, [](const FieldDecl *FD) {
      return FD->getParent()->isUnion() || FD->isBitField();
    });
  }

public:
  ExemptReadFinder(const VarDecl *VD, const MemberPath &Path, bool AnyMember,
                   llvm::SmallPtrSetImpl<const DeclRefExpr *> &Exempt)
      : VD(VD), Path(Path), AnyMember(AnyMember || inUnion(Path)),
        Exempt(Exempt) {}

  void find(const Expr *E, bool InBitwise) {
    E = E->IgnoreParens();
    if (const auto *CE = dyn_cast<CastExpr>(E)) {
      const Expr *Sub = CE->getSubExpr();
      if (CE->getCastKind() == CK_LValueToRValue ||
          CE->getCastKind() == CK_NoOp) {
        MemberPath P;
        const DeclRefExpr *DRE = getMSRTCReadVariable(Sub, &P);
        if (DRE && DRE->getDecl() == VD) {
          if (InBitwise && (AnyMember || inUnion(P) || P == Path))
            Exempt.insert(DRE);
          return;
        }
      }
      // An assignment of a bool compares; cl folds some of these, so none of
      // them is checked here.
      if (CE->getType()->isBooleanType() && !Sub->getType()->isBooleanType() &&
          !VD->getType()->isBooleanType())
        return;
      return find(Sub, InBitwise);
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      if (BO->isComparisonOp() || BO->isLogicalOp() || BO->isAssignmentOp())
        return;
      InBitwise |= BO->isBitwiseOp();
      find(BO->getLHS(), InBitwise);
      find(BO->getRHS(), InBitwise);
      return;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      if (UO->getOpcode() != UO_LNot && !UO->isIncrementDecrementOp())
        find(UO->getSubExpr(), InBitwise);
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(E)) {
      find(CO->getTrueExpr(), InBitwise);
      find(CO->getFalseExpr(), InBitwise);
      return;
    }
    if (isa<LambdaExpr, StmtExpr, BlockExpr, UnaryExprOrTypeTraitExpr,
            BinaryConditionalOperator, OpaqueValueExpr>(E))
      return;
    for (const Stmt *Child : E->children())
      if (const auto *Sub = dyn_cast_or_null<Expr>(Child))
        find(Sub, InBitwise);
  }
};
} // namespace

static bool isMSRTCBitwiseAssignment(const BinaryOperator *E) {
  switch (E->getOpcode()) {
  case BO_AndAssign:
  case BO_XorAssign:
  case BO_OrAssign:
    return true;
  default:
    return E->getLHS()->refersToBitField();
  }
}

/// Whether the compound assignment \p E reads its left side without a check.
bool CodeGenFunction::isMSRTCExemptCompoundRead(const BinaryOperator *E) const {
  return (MSRuntimeChecks & LangOptions::MSRTC_Uninit) &&
         isMSRTCBitwiseAssignment(E);
}

/// Called before the operands of the assignment \p E are emitted.
void CodeGenFunction::FindMSRTCExemptReads(const BinaryOperator *E) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || !E->isAssignmentOp())
    return;
  MemberPath Path;
  const DeclRefExpr *DRE = getMSRTCReadVariable(E->getLHS(), &Path);
  if (!DRE)
    return;
  ExemptReadFinder(cast<VarDecl>(DRE->getDecl()), Path,
                   E->getLHS()->refersToBitField(), MSRTCExemptReads)
      .find(E->getRHS(), isMSRTCBitwiseAssignment(E));
}

/// The same for the initializer of a variable.
void CodeGenFunction::FindMSRTCExemptReads(const VarDecl &D, const Expr *Init) {
  if (!(MSRuntimeChecks & LangOptions::MSRTC_Uninit) || !Init ||
      !D.getType()->isScalarType())
    return;
  ExemptReadFinder(&D, MemberPath(), /*AnyMember=*/false, MSRTCExemptReads)
      .find(Init, /*InBitwise=*/false);
}
