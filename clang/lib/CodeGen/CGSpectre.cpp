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
//    side) and !; optimized, also a local bool set from one. Equality tests
//    and switch are no guards. Only a local variable or a parameter compared
//    directly counts (a field, a global, a static or *p compared is no
//    guard); optimized x64 code also takes an array element with a variable
//    index. Optimized: a variable assigned in an enclosing loop (an induction
//    variable) is no guard, a 64-bit comparison on x86 is none, and on x64 the
//    variable of an enclosing switch is none (its value is known per case).
//    At /Od the condition of a for or while loop guards the loop body.
//  * A use is a value from the guarded variable that leaks: a load whose
//    address is computed from it (also through local variables initialized
//    from it) or a read of the variable where it lives in memory (at /Od
//    every local, on x86 every parameter), whose value is returned, passed to
//    a call, used in the address of another load or kept in a local variable
//    that leaks; and any argument of a call computed from the variable. A
//    value stored to memory or dropped does not leak; a store address is no
//    use.
//  * At /Od inside a loop, a guard from outside the loop or from an if inside
//    it only counts calls; a loop guard counts calls, returned values and
//    loads used in an address.
//  * The LFENCE starts the innermost branch (then, else, ?: arm, /Od loop
//    body) holding such a use, unless an LFENCE already starts an enclosing
//    branch. Optimized: the statements after an if whose branch does not fall
//    through count as its other branch; loop bodies are part of the branch
//    around them; when both sides of an if need one, one LFENCE goes before
//    the if; on x64 an if whose two sides return the same array's elements is
//    left alone (cl selects the index there).
//
//===----------------------------------------------------------------------===//

#include "CodeGenFunction.h"
#include "CodeGenModule.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/StmtCXX.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicsX86.h"

using namespace clang;
using namespace CodeGen;

namespace {

/// Where a value goes.
enum UseCtx : unsigned {
  C_None = 0,    // dropped, stored to memory, a condition
  C_Call = 1,    // a call argument
  C_Return = 2,  // the returned value
  C_Address = 4, // the address of a load
  C_Local = 8,   // a local variable that leaks
};
constexpr unsigned AllUses = C_Call | C_Return | C_Address | C_Local;

/// The variables (and, optimized x64, array elements by their profile) a
/// guard compares, and the uses it counts.
struct GuardKeys {
  llvm::SmallPtrSet<const VarDecl *, 4> Vars;
  llvm::DenseSet<unsigned> Elems;
  unsigned Accept = AllUses;
  bool empty() const { return Vars.empty() && Elems.empty(); }
};

class SpectreV1Finder {
  ASTContext &Ctx;
  llvm::SmallPtrSetImpl<const Stmt *> &Sites;
  bool Optimize;
  bool Is32;
  /// Guards of the branches around the current point, outermost first.
  SmallVector<GuardKeys, 8> Guards;
  /// Variables assigned in the loops around the current point (optimized).
  SmallVector<llvm::SmallPtrSet<const VarDecl *, 8>, 4> LoopModified;
  /// Variables of the switches around the current point (optimized x64).
  SmallVector<const VarDecl *, 2> SwitchVars;
  /// Local variables whose value leaks.
  llvm::SmallPtrSet<const VarDecl *, 16> Leaky;
  /// An LFENCE already starts a branch around the current point.
  bool Fenced = false;
  /// Where the expression being walked goes (for ?: arms).
  unsigned CurCtx = C_None;

public:
  SpectreV1Finder(ASTContext &Ctx, llvm::SmallPtrSetImpl<const Stmt *> &Sites,
                  bool Optimize, bool Is32)
      : Ctx(Ctx), Sites(Sites), Optimize(Optimize), Is32(Is32) {}

  void run(const Stmt *Body) {
    findLeaky(Body);
    walk(Body);
  }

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

  // ---- leaking locals ------------------------------------------------------

  /// Finds the locals read where their value leaks (\p S goes to \p C) and
  /// the locals each local is assigned from.
  void leakWalk(const Stmt *S, unsigned C,
                llvm::DenseMap<const VarDecl *,
                               llvm::SmallPtrSet<const VarDecl *, 4>> &From) {
    if (!S || isOpaque(S))
      return;
    auto Each = [&](const Stmt *Child, unsigned CC) {
      leakWalk(Child, CC, From);
    };
    if (const auto *R = dyn_cast<ReturnStmt>(S)) {
      Each(R->getRetValue(), C_Return);
      return;
    }
    if (const auto *CE = dyn_cast<CallExpr>(S)) {
      Each(CE->getCallee(), C_None);
      for (const Expr *A : CE->arguments())
        Each(A, C_Call);
      return;
    }
    if (const auto *CE = dyn_cast<CXXConstructExpr>(S)) {
      for (const Expr *A : CE->arguments())
        Each(A, C_Call);
      return;
    }
    if (const auto *DS = dyn_cast<DeclStmt>(S)) {
      for (const Decl *D : DS->decls())
        if (const auto *VD = dyn_cast<VarDecl>(D))
          if (const Expr *Init = VD->getInit()) {
            collectReads(Init, From[VD]);
            Each(Init, C_None);
          }
      return;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(S)) {
      if (BO->isAssignmentOp()) {
        if (const VarDecl *VD = localVar(BO->getLHS()))
          collectReads(BO->getRHS(), From[VD]);
        // A store address leaks like a load address.
        for (const Expr *A : addressParts(BO->getLHS()))
          Each(A, C_Address);
        Each(BO->getRHS(), C);
        return;
      }
      // /Od computes a comparison with a branch: its operands go nowhere.
      if (BO->isComparisonOp() || BO->isLogicalOp()) {
        Each(BO->getLHS(), Optimize ? C : C_None);
        Each(BO->getRHS(), Optimize ? C : C_None);
        return;
      }
    }
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(S)) {
      if (ICE->getCastKind() == CK_LValueToRValue) {
        const Expr *LV = ICE->getSubExpr()->IgnoreParens();
        if (const VarDecl *VD = localVar(LV)) {
          if (C & (C_Call | C_Return | C_Address))
            Leaky.insert(VD);
          return;
        }
        for (const Expr *A : addressParts(LV))
          Each(A, C_Address);
        return;
      }
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(S)) {
      Each(CO->getCond(), C_None);
      Each(CO->getTrueExpr(), C);
      Each(CO->getFalseExpr(), C);
      return;
    }
    // Statements drop the values of their children.
    if (!isa<Expr>(S)) {
      for (const Stmt *Child : S->children())
        Each(Child, C_None);
      return;
    }
    for (const Stmt *Child : S->children())
      Each(Child, C);
  }

  /// The locals read in \p S.
  void collectReads(const Stmt *S, llvm::SmallPtrSetImpl<const VarDecl *> &R) {
    if (!S || isOpaque(S))
      return;
    if (const auto *DRE = dyn_cast<DeclRefExpr>(S))
      if (const auto *VD = dyn_cast<VarDecl>(DRE->getDecl()))
        if (VD->hasLocalStorage())
          R.insert(VD);
    for (const Stmt *Child : S->children())
      collectReads(Child, R);
  }

  void findLeaky(const Stmt *Body) {
    llvm::DenseMap<const VarDecl *, llvm::SmallPtrSet<const VarDecl *, 4>>
        From;
    leakWalk(Body, C_None, From);
    // A local assigned from a leaking local leaks what it is computed from.
    bool Changed = true;
    while (Changed) {
      Changed = false;
      for (auto &KV : From)
        if (Leaky.count(KV.first))
          for (const VarDecl *VD : KV.second)
            Changed |= Leaky.insert(VD).second;
    }
  }

  /// The subexpressions of the lvalue \p LV that compute its address.
  static SmallVector<const Expr *, 2> addressParts(const Expr *LV) {
    LV = LV->IgnoreParens();
    if (const auto *ASE = dyn_cast<ArraySubscriptExpr>(LV))
      return {ASE->getBase(), ASE->getIdx()};
    if (const auto *UO = dyn_cast<UnaryOperator>(LV))
      if (UO->getOpcode() == UO_Deref)
        return {UO->getSubExpr()};
    if (const auto *ME = dyn_cast<MemberExpr>(LV)) {
      if (ME->isArrow())
        return {ME->getBase()};
      return addressParts(ME->getBase());
    }
    return {};
  }

  // ---- guards --------------------------------------------------------------

  void addGuardOperand(const Expr *E, GuardKeys &G) {
    if (const VarDecl *VD = localVar(E)) {
      if (Optimize && modifiedInLoop(VD))
        return;
      if (llvm::is_contained(SwitchVars, VD))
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

  void collectGuards(const Expr *E, bool Polarity, GuardKeys &G,
                     unsigned Depth = 0) {
    E = E->IgnoreParenImpCasts();
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      if (UO->getOpcode() == UO_LNot)
        collectGuards(UO->getSubExpr(), !Polarity, G, Depth);
      return;
    }
    // bool b = x < 100; if (b): a guard when optimizing.
    if (const VarDecl *VD = localVar(E)) {
      if (Optimize && Depth < 4 && VD->getType()->isBooleanType())
        if (const Expr *Init = VD->getInit())
          if (!modifiedInLoop(VD))
            collectGuards(Init, Polarity, G, Depth + 1);
      return;
    }
    const auto *BO = dyn_cast<BinaryOperator>(E);
    if (!BO)
      return;
    switch (BO->getOpcode()) {
    case BO_LAnd:
      if (Polarity) {
        collectGuards(BO->getLHS(), true, G, Depth);
        collectGuards(BO->getRHS(), true, G, Depth);
      }
      return;
    case BO_LOr:
      if (!Polarity) {
        collectGuards(BO->getLHS(), false, G, Depth);
        collectGuards(BO->getRHS(), false, G, Depth);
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

  GuardKeys guardsOf(const Expr *Cond, bool Polarity,
                     unsigned Accept = AllUses) {
    GuardKeys G;
    G.Accept = Accept;
    if (Cond)
      collectGuards(Cond, Polarity, G);
    return G;
  }

  /// At /Od an if inside a loop only counts calls.
  unsigned ifAccept() const {
    return !Optimize && InOdLoop ? unsigned(C_Call) : AllUses;
  }
  unsigned InOdLoop = 0;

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

  bool related(const GuardKeys &K, unsigned Use) const {
    for (const GuardKeys &G : Guards) {
      if (!(G.Accept & Use))
        continue;
      for (const VarDecl *VD : K.Vars)
        if (G.Vars.count(VD))
          return true;
      for (unsigned H : K.Elems)
        if (G.Elems.count(H))
          return true;
    }
    return false;
  }

  bool relatedKeysOf(const Stmt *S, unsigned Use) {
    GuardKeys K;
    llvm::SmallPtrSet<const VarDecl *, 8> Seen;
    collectKeys(S, K, Seen);
    return related(K, Use);
  }

  /// Whether reading the lvalue \p LV, whose value goes to \p C, is a use.
  bool loadUses(const Expr *LV, unsigned C) {
    if (!C)
      return false;
    LV = LV->IgnoreParens();
    if (const auto *DRE = dyn_cast<DeclRefExpr>(LV)) {
      // The variable itself, where it lives in memory.
      const auto *VD = dyn_cast<VarDecl>(DRE->getDecl());
      if (!VD || !VD->hasLocalStorage() || !(C & (C_Return | C_Call)))
        return false;
      bool InMemory = !Optimize || (Is32 && isa<ParmVarDecl>(VD)) ||
                      (C == C_Return && !LoopModified.empty());
      return InMemory && relatedKeysOf(DRE, C);
    }
    for (const Expr *A : addressParts(LV))
      if (relatedKeysOf(A, C))
        return true;
    return false;
  }

  /// Whether \p S, outside the branches nested in it, uses a guarded value;
  /// its value goes to \p C.
  bool directUse(const Stmt *S, unsigned C = C_None) {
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
    if (const auto *R = dyn_cast<ReturnStmt>(S))
      return directUse(R->getRetValue(), C_Return);
    if (const auto *CE = dyn_cast<CallExpr>(S)) {
      for (const Expr *Arg : CE->arguments())
        if (relatedKeysOf(Arg, C_Call) || directUse(Arg, C_Call))
          return true;
      return directUse(CE->getCallee());
    }
    if (const auto *CE = dyn_cast<CXXConstructExpr>(S)) {
      for (const Expr *Arg : CE->arguments())
        if (relatedKeysOf(Arg, C_Call) || directUse(Arg, C_Call))
          return true;
      return false;
    }
    if (const auto *DS = dyn_cast<DeclStmt>(S)) {
      for (const Decl *D : DS->decls())
        if (const auto *VD = dyn_cast<VarDecl>(D))
          if (directUse(VD->getInit(),
                        Leaky.count(VD) ? unsigned(C_Local) : C_None))
            return true;
      return false;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(S)) {
      if (BO->isAssignmentOp()) {
        const VarDecl *VD = localVar(BO->getLHS());
        unsigned RC = VD && Leaky.count(VD) ? unsigned(C_Local) : C_None;
        // A store: what it stores goes to memory; a load in its address is
        // a use.
        for (const Expr *A : addressParts(BO->getLHS()))
          if (directUse(A, C_Address))
            return true;
        if (BO->isCompoundAssignmentOp() && loadUses(BO->getLHS(), RC))
          return true;
        return directUse(BO->getRHS(), RC);
      }
      // /Od computes a comparison with a branch: its operands go nowhere.
      if (BO->isLogicalOp() || BO->isComparisonOp())
        return directUse(BO->getLHS(), Optimize ? C : C_None) ||
               directUse(BO->getRHS(), Optimize ? C : C_None);
      if (BO->isCommaOp())
        return directUse(BO->getLHS()) || directUse(BO->getRHS(), C);
    }
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(S)) {
      if (ICE->getCastKind() == CK_LValueToRValue) {
        const Expr *LV = ICE->getSubExpr()->IgnoreParens();
        if (loadUses(LV, C))
          return true;
        // A load in the address of this one.
        for (const Expr *A : addressParts(LV))
          if (directUse(A, C_Address))
            return true;
        return false;
      }
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(S))
      if (UO->isIncrementDecrementOp()) {
        const Expr *LV = UO->getSubExpr();
        if (loadUses(LV, C))
          return true;
        for (const Expr *A : addressParts(LV))
          if (directUse(A, C_Address))
            return true;
        return false;
      }
    // An expression statement: its value is dropped.
    unsigned CC = isa<Expr>(S) ? C : C_None;
    for (const Stmt *Child : S->children())
      if (directUse(Child, CC))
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

  /// Whether a branch is "return a[i]" and the array a: on x64 cl selects the
  /// index when both sides of an if read the same array.
  static const ValueDecl *returnedArray(const Stmt *S) {
    while (const auto *CS = dyn_cast_or_null<CompoundStmt>(S)) {
      if (CS->size() != 1)
        return nullptr;
      S = CS->body_front();
    }
    const auto *R = dyn_cast_or_null<ReturnStmt>(S);
    if (!R || !R->getRetValue())
      return nullptr;
    return arrayOf(R->getRetValue());
  }

  /// The array \p E reads an element of ("a[i]"), if any.
  static const ValueDecl *arrayOf(const Expr *E) {
    const auto *ASE = dyn_cast<ArraySubscriptExpr>(E->IgnoreParenImpCasts());
    if (!ASE)
      return nullptr;
    if (const auto *DRE =
            dyn_cast<DeclRefExpr>(ASE->getBase()->IgnoreParenImpCasts()))
      if (DRE->getType()->isArrayType())
        return DRE->getDecl();
    return nullptr;
  }

  /// Optimized: an LFENCE on both sides of \p If becomes one before it; on
  /// x64 none when both sides return the same array's elements (k21).
  void joinSides(const Stmt *If, const Stmt *A, bool AddedA, const Stmt *B,
                 bool AddedB) {
    if (!Optimize || (!AddedA && !AddedB))
      return;
    const ValueDecl *VA = returnedArray(A);
    if (!Is32 && VA && VA == returnedArray(B)) {
      Sites.erase(A);
      Sites.erase(B);
      return;
    }
    if (!AddedA || !AddedB)
      return;
    Sites.erase(A);
    Sites.erase(B);
    Sites.insert(If);
  }

  /// Returns whether an LFENCE was put at \p Key.
  bool branch(ArrayRef<const Stmt *> Body, const Stmt *Key, GuardKeys G) {
    Guards.push_back(std::move(G));
    bool SavedFenced = Fenced;
    bool Added = false;
    if (!Fenced) {
      bool Use = false;
      for (const Stmt *S : Body)
        if ((Use = directUse(S, Body.size() == 1 && isa<Expr>(S) ? CurCtx
                                                                  : C_None)))
          break;
      // An arm of a ?: that is loaded as an lvalue (C++): the arm is read.
      if (!Use && Body.size() == 1 && CurCtx)
        if (const auto *E = dyn_cast<Expr>(Body.front()))
          if (E->isGLValue()) {
            Use = loadUses(E, CurCtx);
            for (const Expr *A : addressParts(E))
              Use = Use || directUse(A, C_Address);
          }
      if (Use) {
        Added = Sites.insert(Key).second;
        Fenced = true;
      }
    }
    walkList(Body);
    Fenced = SavedFenced;
    Guards.pop_back();
    return Added;
  }

  bool branch(const Stmt *S, GuardKeys G) {
    if (!S)
      return false;
    const Stmt *One[] = {S};
    return branch(ArrayRef<const Stmt *>(One), S, std::move(G));
  }

  void walkList(ArrayRef<const Stmt *> List) {
    for (size_t I = 0, N = List.size(); I != N; ++I) {
      const Stmt *S = List[I];
      // if (x >= n) return; a[x]: the rest is the other branch.
      const auto *If = dyn_cast_or_null<IfStmt>(S);
      if (Optimize && If && !If->getElse() && !If->isConsteval() &&
          I + 1 != N && !fallsThrough(If->getThen())) {
        bool AddedThen = walkIf(If);
        bool AddedRest =
            branch(List.drop_front(I + 1), List[I + 1],
                   guardsOf(If->getCond(), false, ifAccept()));
        joinSides(If, If->getThen(), AddedThen, List[I + 1], AddedRest);
        return;
      }
      walk(S);
    }
  }

  /// Walks an if; returns whether its then branch got an LFENCE.
  bool walkIf(const IfStmt *If) {
    walk(If->getInit());
    walk(If->getConditionVariableDeclStmt());
    walk(If->getCond());
    if (If->isConsteval())
      return false;
    bool AddedThen =
        branch(If->getThen(), guardsOf(If->getCond(), true, ifAccept()));
    if (const Stmt *Else = If->getElse()) {
      bool AddedElse =
          branch(Else, guardsOf(If->getCond(), false, ifAccept()));
      joinSides(If, If->getThen(), AddedThen, Else, AddedElse);
    }
    return AddedThen;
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

  /// /Od: a loop. Guards from outside only count calls in it; a for or
  /// while condition guards the body.
  void walkOdLoop(const Stmt *S) {
    SmallVector<unsigned, 8> Saved;
    for (GuardKeys &G : Guards) {
      Saved.push_back(G.Accept);
      G.Accept &= C_Call;
    }
    ++InOdLoop;
    const Stmt *Body = nullptr;
    const Expr *Cond = nullptr;
    if (const auto *F = dyn_cast<ForStmt>(S)) {
      walk(F->getInit());
      walk(F->getConditionVariableDeclStmt());
      walk(F->getCond());
      Cond = F->getCond();
      Body = F->getBody();
      walk(F->getInc());
    } else if (const auto *W = dyn_cast<WhileStmt>(S)) {
      walk(W->getConditionVariableDeclStmt());
      walk(W->getCond());
      Cond = W->getCond();
      Body = W->getBody();
    } else if (const auto *D = dyn_cast<DoStmt>(S)) {
      walk(D->getBody());
      walk(D->getCond());
    } else if (const auto *R = dyn_cast<CXXForRangeStmt>(S)) {
      walk(R->getInit());
      walk(R->getRangeStmt());
      walk(R->getBody());
    }
    if (Body) {
      unsigned SavedCtx = CurCtx;
      CurCtx = C_None;
      branch(Body, guardsOf(Cond, true, C_Call | C_Return | C_Address));
      CurCtx = SavedCtx;
    }
    --InOdLoop;
    for (size_t I = 0; I != Saved.size(); ++I)
      Guards[I].Accept = Saved[I];
  }

  /// Walks the children of \p S whose values go to \p C.
  void walkChildren(const Stmt *S, unsigned C) {
    unsigned Saved = CurCtx;
    for (const Stmt *Child : S->children()) {
      CurCtx = C;
      walk(Child);
    }
    CurCtx = Saved;
  }

  void walk(const Stmt *S) {
    if (!S || isOpaque(S))
      return;
    if (isLoop(S)) {
      if (!Optimize) {
        walkOdLoop(S);
        return;
      }
      LoopModified.emplace_back();
      collectModified(S, LoopModified.back());
      walkChildren(S, C_None);
      LoopModified.pop_back();
      return;
    }
    if (const auto *Sw = dyn_cast<SwitchStmt>(S)) {
      const VarDecl *VD = Optimize && !Is32 && Sw->getCond()
                              ? localVar(Sw->getCond())
                              : nullptr;
      if (VD)
        SwitchVars.push_back(VD);
      walkChildren(S, C_None);
      if (VD)
        SwitchVars.pop_back();
      return;
    }
    if (const auto *If = dyn_cast<IfStmt>(S)) {
      walkIf(If);
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(S)) {
      unsigned Saved = CurCtx;
      CurCtx = C_None;
      walk(CO->getCond());
      CurCtx = Saved;
      bool AddedT =
          branch(CO->getTrueExpr(), guardsOf(CO->getCond(), true, ifAccept()));
      CurCtx = Saved;
      bool AddedF = branch(CO->getFalseExpr(),
                           guardsOf(CO->getCond(), false, ifAccept()));
      CurCtx = Saved;
      // Optimized: one LFENCE for both arms (k14); on x64 none when both arms
      // read the same array (cl selects the index).
      if (Optimize && (AddedT || AddedF)) {
        const ValueDecl *VA = arrayOf(CO->getTrueExpr());
        if (!Is32 && VA && VA == arrayOf(CO->getFalseExpr())) {
          Sites.erase(CO->getTrueExpr());
          Sites.erase(CO->getFalseExpr());
        } else if (AddedT && AddedF) {
          Sites.erase(CO->getFalseExpr());
        }
      }
      return;
    }
    if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
      SmallVector<const Stmt *, 16> List(CS->body_begin(), CS->body_end());
      unsigned Saved = CurCtx;
      CurCtx = C_None;
      walkList(List);
      CurCtx = Saved;
      return;
    }
    if (isa<ReturnStmt>(S)) {
      walkChildren(S, C_Return);
      return;
    }
    if (const auto *CE = dyn_cast<CallExpr>(S)) {
      walkChildren(S, C_Call);
      (void)CE;
      return;
    }
    if (const auto *DS = dyn_cast<DeclStmt>(S)) {
      unsigned Saved = CurCtx;
      for (const Decl *D : DS->decls())
        if (const auto *VD = dyn_cast<VarDecl>(D)) {
          CurCtx = Leaky.count(VD) ? unsigned(C_Local) : C_None;
          walk(VD->getInit());
        }
      CurCtx = Saved;
      return;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(S)) {
      if (BO->isAssignmentOp()) {
        const VarDecl *VD = localVar(BO->getLHS());
        unsigned Saved = CurCtx;
        CurCtx = C_None;
        walk(BO->getLHS());
        CurCtx = VD && Leaky.count(VD) ? unsigned(C_Local) : C_None;
        walk(BO->getRHS());
        CurCtx = Saved;
        return;
      }
    }
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(S))
      if (ICE->getCastKind() == CK_LValueToRValue) {
        // (c ? a[i] : b[j]) loaded: the arms are what is read.
        walkChildren(S, isa<ConditionalOperator>(
                            ICE->getSubExpr()->IgnoreParens())
                            ? CurCtx
                            : unsigned(C_Address));
        return;
      }
    // Statements drop their children's values; expressions pass them on.
    walkChildren(S, isa<Expr>(S) ? CurCtx : unsigned(C_None));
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
  // Each LFENCE stays where it is, once: cl keeps one per mitigation point.
  // A distinct asm text per point keeps the optimizer from merging two
  // (sinking, tail merging) and noduplicate from copying one (unrolling,
  // unswitching). Also for /arch:IA32 (cl emits the instruction there too).
  llvm::FunctionType *FTy = llvm::FunctionType::get(VoidTy, false);
  llvm::InlineAsm *IA = llvm::InlineAsm::get(
      FTy,
      ("lfence ${:comment} spectre " + llvm::Twine(MSSpectreFenceCount++))
          .str(),
      "~{memory}", /*hasSideEffects=*/true);
  llvm::CallInst *CI = Builder.CreateCall(FTy, IA);
  CI->addFnAttr(llvm::Attribute::NoDuplicate);
  CI->addFnAttr(llvm::Attribute::NoUnwind);
}
