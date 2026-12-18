//===--- CGSpectre.cpp - LFENCE placement for /Qspectre -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-SPECTRE: where cl /Qspectre (Spectre variant 1) puts an LFENCE, from
// probes of cl 14.51 on x64 and x86 at /Od /O1 /O2 (black box, listings):
//
//  * A guard is a relational comparison (< <= > >=, either polarity) of the
//    condition of an if or of a ?:, alone or under && (true side), || (false
//    side) and !. Equality tests, loop conditions and switch are no guards.
//    Only a local variable or a parameter compared directly counts (a field,
//    a global, a static or *p compared is no guard); optimized x64 code also
//    takes an array element with a variable index. A variable assigned in an
//    enclosing loop (an induction variable) is no guard when optimizing. A
//    64-bit comparison on x86 is no guard when optimizing.
//  * A use of a guarded variable is a load whose address is computed from it
//    (also through local variables initialized from it), an argument of a
//    call computed from it, and a read of the variable itself where it lives
//    in memory: at /Od every local variable, on x86 every parameter. The
//    address of a store is no use.
//  * The LFENCE starts the innermost branch (then, else, ?: arm) holding such
//    a use, unless an LFENCE already starts an enclosing branch. When
//    optimizing, the statements after an if whose branch does not fall
//    through also count as its other branch, and loop bodies are part of the
//    branch around them; at /Od loop bodies are left alone.
//
// Not the same as cl in rare cases (tasks/BACKLOG.md, B14): a guard on an
// array element inside a loop at /Od, a bool variable set from a comparison,
// branches cl turns into a conditional move.
//
//===----------------------------------------------------------------------===//

#include "CodeGenFunction.h"
#include "CodeGenModule.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/StmtCXX.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicsX86.h"

using namespace clang;
using namespace CodeGen;

namespace {

/// The variables (and, optimized x64, array elements by their profile) a
/// guard compares.
struct GuardKeys {
  llvm::SmallPtrSet<const VarDecl *, 4> Vars;
  llvm::DenseSet<unsigned> Elems;
  bool empty() const { return Vars.empty() && Elems.empty(); }
};

class SpectreV1Finder {
  ASTContext &Ctx;
  llvm::SmallPtrSetImpl<const Stmt *> &Sites;
  bool Optimize;
  bool Is32;
  /// Guards of the branches around the current point, outermost first.
  SmallVector<GuardKeys, 8> Guards;
  /// Variables assigned in the loops around the current point.
  SmallVector<llvm::SmallPtrSet<const VarDecl *, 8>, 4> LoopModified;
  /// An LFENCE already starts a branch around the current point.
  bool Fenced = false;

public:
  SpectreV1Finder(ASTContext &Ctx, llvm::SmallPtrSetImpl<const Stmt *> &Sites,
                  bool Optimize, bool Is32)
      : Ctx(Ctx), Sites(Sites), Optimize(Optimize), Is32(Is32) {}

  void run(const Stmt *Body) { walk(Body); }

private:
  static bool isLoop(const Stmt *S) {
    return isa<ForStmt, WhileStmt, DoStmt, CXXForRangeStmt>(S);
  }
  static bool isOpaque(const Stmt *S) {
    return isa<LambdaExpr, BlockExpr, CapturedStmt>(S);
  }

  unsigned profile(const Expr *E) const {
    llvm::FoldingSetNodeID ID;
    E->Profile(ID, Ctx, /*Canonical=*/true);
    return ID.ComputeHash();
  }

  static const VarDecl *localVar(const Expr *E) {
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E->IgnoreParenCasts()))
      if (const auto *VD = dyn_cast<VarDecl>(DRE->getDecl()))
        if (VD->hasLocalStorage() && !VD->getType()->isReferenceType())
          return VD;
    return nullptr;
  }

  bool modifiedInLoop(const VarDecl *VD) const {
    for (const auto &M : LoopModified)
      if (M.count(VD))
        return true;
    return false;
  }

  // ---- guards --------------------------------------------------------------

  void addGuardOperand(const Expr *E, GuardKeys &G) {
    if (const VarDecl *VD = localVar(E)) {
      if (Optimize && modifiedInLoop(VD))
        return;
      G.Vars.insert(VD);
      // unsigned i = x; if (i < n) ... a[x]: the copy guards x too.
      if (const Expr *Init = VD->getInit())
        if (const VarDecl *From = localVar(Init))
          G.Vars.insert(From);
      return;
    }
    if (!Optimize || Is32)
      return;
    if (const auto *ASE =
            dyn_cast<ArraySubscriptExpr>(E->IgnoreParenImpCasts()))
      if (!ASE->getIdx()->isIntegerConstantExpr(Ctx))
        G.Elems.insert(profile(ASE));
  }

  void collectGuards(const Expr *E, bool Polarity, GuardKeys &G) {
    E = E->IgnoreParenImpCasts();
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      if (UO->getOpcode() == UO_LNot)
        collectGuards(UO->getSubExpr(), !Polarity, G);
      return;
    }
    const auto *BO = dyn_cast<BinaryOperator>(E);
    if (!BO)
      return;
    switch (BO->getOpcode()) {
    case BO_LAnd:
      if (Polarity) {
        collectGuards(BO->getLHS(), true, G);
        collectGuards(BO->getRHS(), true, G);
      }
      return;
    case BO_LOr:
      if (!Polarity) {
        collectGuards(BO->getLHS(), false, G);
        collectGuards(BO->getRHS(), false, G);
      }
      return;
    case BO_LT:
    case BO_GT:
    case BO_LE:
    case BO_GE: {
      if (Optimize && Is32) {
        QualType T = BO->getLHS()->IgnoreParenImpCasts()->getType();
        if (T->isIntegerType() && Ctx.getTypeSize(T) > 32)
          return;
        T = BO->getRHS()->IgnoreParenImpCasts()->getType();
        if (T->isIntegerType() && Ctx.getTypeSize(T) > 32)
          return;
      }
      addGuardOperand(BO->getLHS(), G);
      addGuardOperand(BO->getRHS(), G);
      return;
    }
    default:
      return;
    }
  }

  GuardKeys guardsOf(const Expr *Cond, bool Polarity) {
    GuardKeys G;
    if (Cond)
      collectGuards(Cond, Polarity, G);
    return G;
  }

  // ---- uses ----------------------------------------------------------------

  /// The variables \p E is computed from, through the initializers of local
  /// variables, and the array elements it reads.
  void collectKeys(const Stmt *S, GuardKeys &K,
                   llvm::SmallPtrSetImpl<const VarDecl *> &Seen) {
    if (!S || isOpaque(S))
      return;
    if (const auto *DRE = dyn_cast<DeclRefExpr>(S)) {
      if (const auto *VD = dyn_cast<VarDecl>(DRE->getDecl()))
        if (Seen.insert(VD).second) {
          K.Vars.insert(VD);
          if (VD->hasLocalStorage())
            if (const Expr *Init = VD->getInit())
              collectKeys(Init, K, Seen);
        }
      return;
    }
    if (const auto *ASE = dyn_cast<ArraySubscriptExpr>(S))
      if (Optimize && !Is32)
        K.Elems.insert(profile(ASE));
    for (const Stmt *Child : S->children())
      collectKeys(Child, K, Seen);
  }

  bool related(const GuardKeys &K) const {
    for (const GuardKeys &G : Guards) {
      for (const VarDecl *VD : K.Vars)
        if (G.Vars.count(VD))
          return true;
      for (unsigned H : K.Elems)
        if (G.Elems.count(H))
          return true;
    }
    return false;
  }

  bool relatedKeysOf(const Stmt *S) {
    GuardKeys K;
    llvm::SmallPtrSet<const VarDecl *, 8> Seen;
    collectKeys(S, K, Seen);
    return related(K);
  }

  /// Whether the memory access \p LV (an lvalue that is read) uses a guarded
  /// value.
  bool loadUses(const Expr *LV) {
    LV = LV->IgnoreParens();
    if (const auto *ASE = dyn_cast<ArraySubscriptExpr>(LV))
      return relatedKeysOf(ASE->getBase()) || relatedKeysOf(ASE->getIdx());
    if (const auto *UO = dyn_cast<UnaryOperator>(LV))
      if (UO->getOpcode() == UO_Deref)
        return relatedKeysOf(UO->getSubExpr());
    if (const auto *ME = dyn_cast<MemberExpr>(LV)) {
      if (ME->isArrow())
        return relatedKeysOf(ME->getBase());
      return loadUses(ME->getBase());
    }
    if (const auto *DRE = dyn_cast<DeclRefExpr>(LV))
      if (const auto *VD = dyn_cast<VarDecl>(DRE->getDecl()))
        if (VD->hasLocalStorage() &&
            (!Optimize || (Is32 && isa<ParmVarDecl>(VD))))
          return relatedKeysOf(DRE);
    return false;
  }

  /// Whether \p S, outside the branches nested in it, uses a guarded value.
  /// \p InStore: \p S computes the address of a store.
  bool directUse(const Stmt *S, bool InStore = false) {
    if (!S || isOpaque(S))
      return false;
    if (!Optimize && isLoop(S))
      return false;
    if (const auto *If = dyn_cast<IfStmt>(S))
      return directUse(If->getInit()) ||
             directUse(If->getConditionVariableDeclStmt()) ||
             directUse(If->getCond());
    if (const auto *CO = dyn_cast<ConditionalOperator>(S))
      return directUse(CO->getCond());
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(S)) {
      if (ICE->getCastKind() == CK_LValueToRValue &&
          (!InStore || !isa<DeclRefExpr>(ICE->getSubExpr()->IgnoreParens())) &&
          loadUses(ICE->getSubExpr()))
        return true;
      return directUse(ICE->getSubExpr(), InStore);
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(S)) {
      if (BO->getOpcode() == BO_Assign)
        return directUse(BO->getLHS(), /*InStore=*/true) ||
               directUse(BO->getRHS());
      if (BO->isCompoundAssignmentOp() && loadUses(BO->getLHS()))
        return true;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(S))
      if (UO->isIncrementDecrementOp() && loadUses(UO->getSubExpr()))
        return true;
    if (const auto *CE = dyn_cast<CallExpr>(S)) {
      for (const Expr *Arg : CE->arguments())
        if (relatedKeysOf(Arg))
          return true;
    }
    for (const Stmt *Child : S->children())
      if (directUse(Child, InStore && !isa<CallExpr>(S)))
        return true;
    return false;
  }

  // ---- branches ------------------------------------------------------------

  static bool fallsThrough(const Stmt *S) {
    while (const auto *CS = dyn_cast_or_null<CompoundStmt>(S)) {
      if (CS->body_empty())
        return true;
      S = CS->body_back();
    }
    if (!S)
      return true;
    if (isa<ReturnStmt, BreakStmt, ContinueStmt, GotoStmt>(S))
      return false;
    if (const auto *E = dyn_cast<Expr>(S))
      if (isa<CXXThrowExpr>(E->IgnoreParenImpCasts()))
        return false;
    return true;
  }

  void branch(ArrayRef<const Stmt *> Body, const Stmt *Key, GuardKeys G) {
    Guards.push_back(std::move(G));
    bool SavedFenced = Fenced;
    if (!Fenced) {
      bool Use = false;
      for (const Stmt *S : Body)
        if ((Use = directUse(S)))
          break;
      if (Use) {
        Sites.insert(Key);
        Fenced = true;
      }
    }
    walkList(Body);
    Fenced = SavedFenced;
    Guards.pop_back();
  }

  void branch(const Stmt *S, GuardKeys G) {
    if (!S)
      return;
    const Stmt *One[] = {S};
    branch(ArrayRef<const Stmt *>(One), S, std::move(G));
  }

  void walkList(ArrayRef<const Stmt *> List) {
    for (size_t I = 0, N = List.size(); I != N; ++I) {
      const Stmt *S = List[I];
      walk(S);
      // if (x >= n) return; a[x]: the rest is the other branch.
      const auto *If = dyn_cast_or_null<IfStmt>(S);
      if (Optimize && If && !If->getElse() && !If->isConsteval() &&
          I + 1 != N && !fallsThrough(If->getThen())) {
        branch(List.drop_front(I + 1), List[I + 1],
               guardsOf(If->getCond(), false));
        return;
      }
    }
  }

  void collectModified(const Stmt *S,
                       llvm::SmallPtrSetImpl<const VarDecl *> &M) {
    if (!S || isOpaque(S))
      return;
    const Expr *Target = nullptr;
    if (const auto *BO = dyn_cast<BinaryOperator>(S)) {
      if (BO->isAssignmentOp())
        Target = BO->getLHS();
    } else if (const auto *UO = dyn_cast<UnaryOperator>(S)) {
      if (UO->isIncrementDecrementOp() || UO->getOpcode() == UO_AddrOf)
        Target = UO->getSubExpr();
    }
    if (Target)
      if (const VarDecl *VD = localVar(Target))
        M.insert(VD);
    for (const Stmt *Child : S->children())
      collectModified(Child, M);
  }

  void walk(const Stmt *S) {
    if (!S || isOpaque(S))
      return;
    if (isLoop(S)) {
      if (!Optimize)
        return;
      LoopModified.emplace_back();
      collectModified(S, LoopModified.back());
      for (const Stmt *Child : S->children())
        walk(Child);
      LoopModified.pop_back();
      return;
    }
    if (const auto *If = dyn_cast<IfStmt>(S)) {
      walk(If->getInit());
      walk(If->getConditionVariableDeclStmt());
      walk(If->getCond());
      if (If->isConsteval())
        return;
      branch(If->getThen(), guardsOf(If->getCond(), true));
      branch(If->getElse(), guardsOf(If->getCond(), false));
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(S)) {
      walk(CO->getCond());
      branch(CO->getTrueExpr(), guardsOf(CO->getCond(), true));
      branch(CO->getFalseExpr(), guardsOf(CO->getCond(), false));
      return;
    }
    if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
      SmallVector<const Stmt *, 16> List(CS->body_begin(), CS->body_end());
      walkList(List);
      return;
    }
    for (const Stmt *Child : S->children())
      walk(Child);
  }
};

} // namespace

void CodeGenFunction::computeMSSpectreFenceSites(const Stmt *Body) {
  MSSpectreFenceSites.clear();
  SpectreV1Finder Finder(
      getContext(), MSSpectreFenceSites,
      CGM.getCodeGenOpts().OptimizationLevel != 0,
      getContext().getTargetInfo().getTriple().getArch() ==
          llvm::Triple::x86);
  Finder.run(Body);
}

void CodeGenFunction::EmitMSSpectreFence() {
  if (!HaveInsertPoint())
    return;
  if (getContext().getTargetInfo().hasFeature("sse2")) {
    Builder.CreateCall(CGM.getIntrinsic(llvm::Intrinsic::x86_sse2_lfence));
    return;
  }
  // /arch:IA32: the instruction is there all the same (cl emits it).
  llvm::FunctionType *FTy = llvm::FunctionType::get(VoidTy, false);
  llvm::InlineAsm *IA =
      llvm::InlineAsm::get(FTy, "lfence", "~{memory}", /*hasSideEffects=*/true);
  Builder.CreateCall(FTy, IA);
}
