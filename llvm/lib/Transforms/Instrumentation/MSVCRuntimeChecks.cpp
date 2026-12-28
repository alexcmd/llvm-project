//===- MSVCRuntimeChecks.cpp - Run-time checks of cl /RTC -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-RTC. Clang marks the functions that cl /RTCs, /RTCu and /RTCc would check
// with the attribute "msvc-rtc" (the letters "s", "u", "c") and their variables
// and reads with metadata (clang/lib/CodeGen/CGMSRuntimeChecks.cpp). This pass
// runs before all others and turns the marks into the code of cl 14.51:
//
// /RTCs: the variables that cl checks (the aggregates, and the others whose
//   address is taken) go to one alloca, each between two guards of at least
//   four bytes. The whole of it is filled with 0xCC at the entry, and each
//   return calls _RTC_CheckStackVars with a table of the variables; it reports
//   those with a guard that is not 0xCCCCCCCC any more. The other variables are
//   filled as well. An _alloca gets 36 bytes more, _RTC_AllocaHelper fills
//   them and puts the block on a list, and _RTC_CheckStackVars2 checks the
//   list.
//
// /RTCu: a variable that is read where it may have no value yet gets a flag,
//   cleared at the entry of its block, set at each assignment and where its
//   address is taken, and tested by each of its reads (_RTC_UninitUse).
//
// Any: the module gets pointers to _RTC_InitBase and _RTC_Shutdown in the
//   sections .rtc$IMZ and .rtc$TMZ, which the CRT runs through.
//
//===----------------------------------------------------------------------===//

#include "llvm/Transforms/Instrumentation/MSVCRuntimeChecks.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DIBuilder.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/IR/DebugInfoMetadata.h"
#include "llvm/IR/EHPersonalities.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/Module.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

using namespace llvm;

#define DEBUG_TYPE "msvc-runtime-checks"

static constexpr StringLiteral FnAttr = "msvc-rtc";
static constexpr StringLiteral VarMD = "msvc.rtc.var";
static constexpr StringLiteral AllocaMD = "msvc.rtc.alloca";
static constexpr StringLiteral UseMD = "msvc.rtc.use";
static constexpr StringLiteral AddrMD = "msvc.rtc.addr";
static constexpr StringLiteral ScopeMD = "msvc.rtc.scope";
static constexpr StringLiteral ReadMD = "msvc.rtc.read";

/// The byte that fills the stack frame.
static constexpr uint8_t FillByte = 0xCC;
/// The largest variable or frame that is filled without a call of memset.
static constexpr uint64_t MaxInlineFill = 256;
/// _RTC_AllocaHelper: the bytes added to an _alloca, and those of them in front
/// of the memory that the program sees.
static constexpr uint64_t AllocaExtra = 36;
static constexpr uint64_t AllocaHeader = 32;

namespace {

/// Bits of the second operand of !msvc.rtc.var.
enum VariableFlags : unsigned {
  VF_Aggregate = 1,
  VF_Uninit = 2, // its reads may be checked
  VF_Catch = 4   // the parameter of a catch
};

struct Variable {
  AllocaInst *AI;
  StringRef Name;
  unsigned Flags;
  MDNode *Scope; // null: the function
};

/// An instruction that uses a variable, and the address of the variable there:
/// its alloca or, in an outlined SEH helper, an llvm.localrecover.
struct VariableUse {
  Instruction *I;
  Instruction *Root;
};

struct VariableUses {
  SmallVector<VariableUse, 8> Reads;
  SmallVector<VariableUse, 8> Defs; // assigned before this instruction
};

class RuntimeChecks {
  Module &M;
  LLVMContext &Ctx;
  const DataLayout &DL;
  Type *Int8Ty, *Int32Ty, *Int64Ty;
  PointerType *PtrTy;

  /// The llvm.localrecover calls by the function that owns the variables.
  DenseMap<Function *, SmallVector<CallInst *, 8>> Recovers;
  /// The funclets of the instructions that a call may be inserted at.
  DenseMap<Instruction *, FuncletPadInst *> Funclets;
  /// Such instructions that belong to no funclet or to several.
  DenseSet<Instruction *> NoFunclet;
  DenseMap<Function *, unsigned> NumNames;

public:
  explicit RuntimeChecks(Module &M)
      : M(M), Ctx(M.getContext()), DL(M.getDataLayout()),
        Int8Ty(Type::getInt8Ty(Ctx)), Int32Ty(Type::getInt32Ty(Ctx)),
        Int64Ty(Type::getInt64Ty(Ctx)), PtrTy(PointerType::getUnqual(Ctx)) {}

  bool run();

private:
  void recordFunclets(Function &F);
  SmallVector<OperandBundleDef, 1> getBundles(Instruction *I);
  GlobalVariable *createConstant(Function &F, Constant *Init,
                                 const Twine &Suffix);
  GlobalVariable *createName(Function &F, StringRef Name);

  void checkUninitialized(Function &F);
  bool collectUses(Instruction *Root, VariableUses &Uses);
  bool mayReadUnassigned(Function &F, const Variable &V,
                         const VariableUses &Uses,
                         ArrayRef<Instruction *> Scopes);

  void checkStack(Function &F);
  void fill(Instruction *Before, AllocaInst *AI);
  void replaceVariable(AllocaInst *AI, AllocaInst *Frame, uint64_t Offset,
                       DIBuilder &DIB);

  void removeMarks(Function &F);
  void addInitializer(StringRef Name, StringRef Section);
};

} // namespace

static bool isMark(const Instruction &I, StringRef Kind) {
  const auto *II = dyn_cast<IntrinsicInst>(&I);
  return II && II->getIntrinsicID() == Intrinsic::fake_use &&
         II->hasMetadata(Kind);
}

static SmallVector<Variable, 8> getVariables(Function &F) {
  SmallVector<Variable, 8> Vars;
  for (Instruction &I : F.getEntryBlock()) {
    auto *AI = dyn_cast<AllocaInst>(&I);
    MDNode *MD = AI ? AI->getMetadata(VarMD) : nullptr;
    if (!MD || !AI->isStaticAlloca() || AI->isSwiftError())
      continue;
    Vars.push_back(
        {AI, cast<MDString>(MD->getOperand(0))->getString(),
         unsigned(mdconst::extract<ConstantInt>(MD->getOperand(1))
                      ->getZExtValue()),
         cast_or_null<MDNode>(MD->getOperand(2).get())});
  }
  return Vars;
}

static IntrinsicInst *getLocalEscape(Function &F) {
  for (Instruction &I : F.getEntryBlock())
    if (auto *II = dyn_cast<IntrinsicInst>(&I))
      if (II->getIntrinsicID() == Intrinsic::localescape)
        return II;
  return nullptr;
}

/// The first instruction of \p F after the allocas of its variables. An _alloca
/// of a constant size may follow them directly. Only the frame and the flags
/// are used at it: they are allocated in front of the entry block.
static Instruction *getStart(Function &F) {
  for (Instruction &I : F.getEntryBlock())
    if (!isa<AllocaInst>(I) || I.hasMetadata(AllocaMD))
      return &I;
  llvm_unreachable("block without a terminator");
}

/// The calls of llvm.localrecover for the alloca \p AI of the function whose
/// calls are \p Recovers.
static SmallVector<CallInst *, 4> getRecovers(AllocaInst *AI,
                                              IntrinsicInst *Escape,
                                              ArrayRef<CallInst *> Recovers) {
  SmallVector<CallInst *, 4> Result;
  if (!Escape)
    return Result;
  for (CallInst *R : Recovers) {
    uint64_t Index = cast<ConstantInt>(R->getArgOperand(2))->getZExtValue();
    if (Index < Escape->arg_size() &&
        Escape->getArgOperand(Index)->stripPointerCasts() == AI)
      Result.push_back(R);
  }
  return Result;
}

void RuntimeChecks::recordFunclets(Function &F) {
  if (!F.hasPersonalityFn() ||
      !isScopedEHPersonality(classifyEHPersonality(F.getPersonalityFn())))
    return;
  DenseMap<BasicBlock *, ColorVector> Colors = colorEHFunclets(F);
  for (BasicBlock &BB : F) {
    auto It = Colors.find(&BB);
    FuncletPadInst *Pad = nullptr;
    bool Unique = It != Colors.end() && It->second.size() == 1;
    if (Unique)
      Pad = dyn_cast<FuncletPadInst>(
          &*It->second.front()->getFirstNonPHIIt());
    for (Instruction &I : BB) {
      if (!isMark(I, UseMD) && !I.hasMetadata(AllocaMD))
        continue;
      if (!Unique)
        NoFunclet.insert(&I);
      else if (Pad)
        Funclets[&I] = Pad;
    }
  }
}

SmallVector<OperandBundleDef, 1> RuntimeChecks::getBundles(Instruction *I) {
  SmallVector<OperandBundleDef, 1> Bundles;
  if (FuncletPadInst *Pad = Funclets.lookup(I))
    Bundles.emplace_back("funclet", static_cast<Value *>(Pad));
  return Bundles;
}

GlobalVariable *RuntimeChecks::createConstant(Function &F, Constant *Init,
                                              const Twine &Suffix) {
  auto *GV = new GlobalVariable(M, Init->getType(), /*isConstant=*/true,
                                GlobalValue::InternalLinkage, Init,
                                F.getName() + Suffix);
  // It goes with the function, unless the code may get to another one, which
  // must not refer to a COMDAT that the linker drops.
  if (F.hasFnAttribute(Attribute::NoInline) && !F.isPresplitCoroutine())
    if (Comdat *C = F.getComdat())
      GV->setComdat(C);
  return GV;
}

GlobalVariable *RuntimeChecks::createName(Function &F, StringRef Name) {
  GlobalVariable *GV =
      createConstant(F, ConstantDataArray::getString(Ctx, Name),
                     "$rtcName$" + Twine(NumNames[&F]++));
  GV->setAlignment(Align(1));
  return GV;
}

//===----------------------------------------------------------------------===//
// /RTCu
//===----------------------------------------------------------------------===//

/// Whether all uses of the address \p V are loads marked as reads.
static bool isOnlyRead(Value *V) {
  return all_of(V->users(), [&](User *U) {
    auto *I = dyn_cast<Instruction>(U);
    return isa_and_nonnull<LoadInst>(I) && I->hasMetadata(ReadMD);
  });
}

/// Collect what happens to the variable at \p Root in its function. Whatever is
/// not known to leave the variable alone assigns it. Returns false for a
/// variable that cannot be followed.
bool RuntimeChecks::collectUses(Instruction *Root, VariableUses &Uses) {
  SmallVector<Value *, 8> Worklist{Root};
  SmallPtrSet<Value *, 8> Seen;
  while (!Worklist.empty()) {
    Value *P = Worklist.pop_back_val();
    if (!Seen.insert(P).second)
      continue;
    for (User *U : P->users()) {
      auto *I = dyn_cast<Instruction>(U);
      if (!I || I->isEHPad())
        return false;
      if (isMark(*I, UseMD)) {
        Uses.Reads.push_back({I, Root});
        continue;
      }
      if (isa<LoadInst>(I) && I->hasMetadata(ReadMD))
        continue;
      if (isa<GetElementPtrInst, BitCastInst, AddrSpaceCastInst>(I)) {
        Worklist.push_back(I);
        continue;
      }
      if (auto *II = dyn_cast<IntrinsicInst>(I)) {
        if (II->isLifetimeStartOrEnd() ||
            II->getIntrinsicID() == Intrinsic::localescape ||
            (II->getIntrinsicID() == Intrinsic::fake_use &&
             !II->hasMetadata(AddrMD)))
          continue;
        auto *MT = dyn_cast<MemTransferInst>(II);
        if (MT && MT->hasMetadata(ReadMD) && MT->getRawDest() != P)
          continue;
      }
      if (auto *PN = dyn_cast<PHINode>(I)) {
        if (!isOnlyRead(PN))
          for (unsigned K = 0, E = PN->getNumIncomingValues(); K != E; ++K)
            if (PN->getIncomingValue(K) == P)
              Uses.Defs.push_back(
                  {PN->getIncomingBlock(K)->getTerminator(), Root});
        continue;
      }
      if (isa<SelectInst>(I) && isOnlyRead(I))
        continue;
      Uses.Defs.push_back({I, Root});
    }
  }
  return true;
}

/// The blocks where the function goes on after a catch of an exception that
/// unwinds to \p Pad.
static void addCatchContinuations(BasicBlock *Pad,
                                  SmallVectorImpl<BasicBlock *> &Blocks) {
  SmallPtrSet<BasicBlock *, 4> Seen;
  while (Pad && Seen.insert(Pad).second) {
    Instruction *I = &*Pad->getFirstNonPHIIt();
    if (auto *CS = dyn_cast<CatchSwitchInst>(I)) {
      for (BasicBlock *Handler : CS->handlers())
        for (User *U : Handler->getFirstNonPHIIt()->users())
          if (auto *CR = dyn_cast<CatchReturnInst>(U))
            Blocks.push_back(CR->getSuccessor());
      Pad = CS->getUnwindDest();
    } else if (isa<CleanupPadInst>(I)) {
      Pad = nullptr;
      for (User *U : I->users())
        if (auto *CR = dyn_cast<CleanupReturnInst>(U))
          Pad = CR->getUnwindDest();
    } else {
      return;
    }
  }
}

/// Whether one of \p Reads can be reached from one of \p Starts without passing
/// one of \p Defs.
static bool reachesRead(ArrayRef<BasicBlock::iterator> Starts,
                        const SmallPtrSetImpl<Instruction *> &Reads,
                        const SmallPtrSetImpl<Instruction *> &Defs,
                        bool HasCXXEH) {
  SmallVector<BasicBlock::iterator, 16> Worklist(Starts);
  SmallPtrSet<BasicBlock *, 16> Visited;
  while (!Worklist.empty()) {
    BasicBlock::iterator It = Worklist.pop_back_val();
    BasicBlock *BB = It->getParent();
    bool Assigned = false;
    for (BasicBlock::iterator E = BB->end(); It != E; ++It) {
      if (Reads.contains(&*It))
        return true;
      if (Defs.contains(&*It)) {
        Assigned = true;
        break;
      }
    }
    if (Assigned)
      continue;
    SmallVector<BasicBlock *, 4> Next;
    auto *Invoke = dyn_cast<InvokeInst>(BB->getTerminator());
    if (Invoke && HasCXXEH) {
      // cl does not see how a C++ exception gets to its handler: a variable
      // whose only doubtful reads are there has no check.
      Next.push_back(Invoke->getNormalDest());
      addCatchContinuations(Invoke->getUnwindDest(), Next);
    } else {
      append_range(Next, successors(BB));
    }
    for (BasicBlock *S : Next)
      if (Visited.insert(S).second)
        Worklist.push_back(S->begin());
  }
  return false;
}

static bool hasCXXEH(Function &F) {
  return F.hasPersonalityFn() &&
         !isAsynchronousEHPersonality(
             classifyEHPersonality(F.getPersonalityFn()));
}

bool RuntimeChecks::mayReadUnassigned(Function &F, const Variable &V,
                                      const VariableUses &Uses,
                                      ArrayRef<Instruction *> Scopes) {
  SmallPtrSet<Instruction *, 16> Reads, Defs;
  SmallPtrSet<Function *, 4> Helpers;
  for (const VariableUse &U : Uses.Reads) {
    Reads.insert(U.I);
    if (U.I->getFunction() != &F)
      Helpers.insert(U.I->getFunction());
  }
  for (const VariableUse &U : Uses.Defs)
    Defs.insert(U.I);

  SmallVector<BasicBlock::iterator, 4> Starts;
  if (V.Scope)
    for (Instruction *I : Scopes)
      Starts.push_back(std::next(I->getIterator()));
  else
    Starts.push_back(F.getEntryBlock().begin());
  if (reachesRead(Starts, Reads, Defs, hasCXXEH(F)))
    return true;
  // A filter or a __finally block runs at some point of its __try block; the
  // flag knows what has been assigned by then.
  return any_of(Helpers, [&](Function *H) {
    return reachesRead({H->getEntryBlock().begin()}, Reads, Defs, hasCXXEH(*H));
  });
}

void RuntimeChecks::checkUninitialized(Function &F) {
  IntrinsicInst *Escape = getLocalEscape(F);
  ArrayRef<CallInst *> FnRecovers;
  if (auto It = Recovers.find(&F); It != Recovers.end())
    FnRecovers = It->second;

  DenseMap<MDNode *, SmallVector<Instruction *, 1>> Scopes;
  for (Instruction &I : instructions(F))
    if (isMark(I, ScopeMD))
      Scopes[I.getMetadata(ScopeMD)].push_back(&I);

  // Decide on all variables before the first change.
  struct CheckedVariable {
    Variable V;
    VariableUses Uses;
    SmallVector<CallInst *, 4> HelperRoots;
  };
  SmallVector<CheckedVariable, 4> Checked;
  for (const Variable &V : getVariables(F)) {
    if (!(V.Flags & VF_Uninit))
      continue;
    CheckedVariable C;
    C.V = V;
    C.HelperRoots = getRecovers(V.AI, Escape, FnRecovers);
    if (!collectUses(V.AI, C.Uses) ||
        !all_of(C.HelperRoots,
                [&](CallInst *R) { return collectUses(R, C.Uses); }))
      continue;
    if (C.Uses.Reads.empty() ||
        !mayReadUnassigned(F, V, C.Uses,
                           V.Scope ? ArrayRef<Instruction *>(Scopes[V.Scope])
                                   : ArrayRef<Instruction *>()))
      continue;
    Checked.push_back(std::move(C));
  }
  if (Checked.empty())
    return;

  Instruction *Start = getStart(F);
  SmallVector<Value *, 8> EscapeArgs;
  if (Escape)
    append_range(EscapeArgs, Escape->args());
  // The flags by the address of their variable.
  DenseMap<Instruction *, Value *> Flags;

  for (CheckedVariable &C : Checked) {
    IRBuilder<> B(&F.getEntryBlock().front());
    B.SetCurrentDebugLocation(DebugLoc());
    AllocaInst *Flag =
        B.CreateAlloca(Int8Ty, nullptr, C.V.Name + ".rtc.assigned");
    Flag->setAlignment(Align(1));
    // The flag of a block is cleared where the block is entered; cl does not
    // report a variable when a jump goes around that.
    B.SetInsertPoint(Start);
    B.SetCurrentDebugLocation(DebugLoc());
    B.CreateStore(B.getInt8(C.V.Scope ? 1 : 0), Flag);
    if (C.V.Scope)
      for (Instruction *I : Scopes[C.V.Scope])
        IRBuilder<>(I).CreateStore(B.getInt8(0), Flag);
    Flags[C.V.AI] = Flag;

    if (!C.HelperRoots.empty()) {
      unsigned Index = EscapeArgs.size();
      EscapeArgs.push_back(Flag);
      for (CallInst *R : C.HelperRoots) {
        IRBuilder<> HB(&*std::next(R->getIterator()));
        Flags[R] = HB.CreateCall(R->getCalledFunction(),
                                 {R->getArgOperand(0), R->getArgOperand(1),
                                  HB.getInt32(Index)},
                                 C.V.Name + ".rtc.assigned");
      }
    }
    SmallPtrSet<Instruction *, 16> Stored;
    for (const VariableUse &U : C.Uses.Defs)
      if (Stored.insert(U.I).second)
        IRBuilder<>(U.I).CreateStore(B.getInt8(1), Flags[U.Root]);
  }

  if (Escape && EscapeArgs.size() != Escape->arg_size()) {
    IRBuilder<> B(Escape);
    B.CreateCall(Escape->getCalledFunction(), EscapeArgs);
    Escape->eraseFromParent();
  }

  FunctionCallee UninitUse = M.getOrInsertFunction(
      "_RTC_UninitUse",
      FunctionType::get(Type::getVoidTy(Ctx), {PtrTy}, false));
  for (CheckedVariable &C : Checked) {
    DenseMap<Function *, GlobalVariable *> Names;
    for (const VariableUse &U : C.Uses.Reads) {
      if (NoFunclet.contains(U.I))
        continue;
      GlobalVariable *&Name = Names[U.I->getFunction()];
      if (!Name)
        Name = createName(*U.I->getFunction(), C.V.Name);
      IRBuilder<> B(U.I);
      Value *Unassigned = B.CreateIsNull(B.CreateLoad(Int8Ty, Flags[U.Root]));
      Instruction *Then =
          SplitBlockAndInsertIfThen(Unassigned, U.I, /*Unreachable=*/false);
      B.SetInsertPoint(Then);
      B.SetCurrentDebugLocation(U.I->getDebugLoc());
      B.CreateCall(UninitUse, {Name}, getBundles(U.I))->setDoesNotThrow();
    }
  }
}

//===----------------------------------------------------------------------===//
// /RTCs
//===----------------------------------------------------------------------===//

/// Whether the program takes the address of the variable \p AI, rather than
/// only loading and storing its value. Its use in an outlined SEH helper does
/// not count, for cl it is one of the function itself.
static bool isAddressTaken(AllocaInst *AI) {
  SmallVector<Value *, 8> Worklist{AI};
  SmallPtrSet<Value *, 8> Seen;
  while (!Worklist.empty()) {
    Value *P = Worklist.pop_back_val();
    if (!Seen.insert(P).second)
      continue;
    for (User *U : P->users()) {
      if (isa<LoadInst, AtomicRMWInst, AtomicCmpXchgInst>(U))
        continue;
      if (auto *SI = dyn_cast<StoreInst>(U)) {
        if (SI->getValueOperand() == P)
          return true;
        continue;
      }
      if (auto *II = dyn_cast<IntrinsicInst>(U)) {
        if (II->getIntrinsicID() == Intrinsic::fake_use &&
            II->hasMetadata(AddrMD))
          return true;
        continue;
      }
      if (isa<GetElementPtrInst, BitCastInst, AddrSpaceCastInst, PHINode,
              SelectInst>(U)) {
        Worklist.push_back(U);
        continue;
      }
      return true;
    }
  }
  return false;
}

void RuntimeChecks::fill(Instruction *Before, AllocaInst *AI) {
  std::optional<TypeSize> Size = AI->getAllocationSize(DL);
  if (!Size || Size->isScalable() || Size->isZero())
    return;
  IRBuilder<> B(Before);
  B.SetCurrentDebugLocation(DebugLoc());
  // The inline form has no limit: it is stores only, whatever the size.
  uint64_t Bytes = Size->getFixedValue();
  if (Bytes <= MaxInlineFill)
    B.CreateMemSetInline(AI, AI->getAlign(), B.getInt8(FillByte),
                         B.getInt64(Bytes));
  else
    B.CreateMemSet(AI, B.getInt8(FillByte), Bytes, AI->getAlign());
}

/// Put the variable \p AI at \p Offset of \p Frame. Each user gets an address
/// of its own, which the selection of instructions folds.
void RuntimeChecks::replaceVariable(AllocaInst *AI, AllocaInst *Frame,
                                    uint64_t Offset, DIBuilder &DIB) {
  replaceDbgDeclare(AI, Frame, DIB, DIExpression::ApplyOffset, Offset);
  DenseMap<BasicBlock *, Value *> EdgeAddresses;
  for (Use &U : make_early_inc_range(AI->uses())) {
    auto *I = cast<Instruction>(U.getUser());
    if (I->isLifetimeStartOrEnd()) {
      I->eraseFromParent();
      continue;
    }
    if (auto *PN = dyn_cast<PHINode>(I)) {
      BasicBlock *Pred = PN->getIncomingBlock(U);
      Value *&Address = EdgeAddresses[Pred];
      if (!Address)
        Address = IRBuilder<>(Pred->getTerminator())
                      .CreateConstInBoundsGEP1_64(Int8Ty, Frame, Offset,
                                                  AI->getName());
      U.set(Address);
      continue;
    }
    U.set(IRBuilder<>(I).CreateConstInBoundsGEP1_64(Int8Ty, Frame, Offset,
                                                    AI->getName()));
  }
  AI->eraseFromParent();
}

void RuntimeChecks::checkStack(Function &F) {
  SmallVector<AllocaInst *, 4> Dynamic;
  for (Instruction &I : instructions(F))
    if (auto *AI = dyn_cast<AllocaInst>(&I))
      if (AI->hasMetadata(AllocaMD) && AI->getAllocatedType()->isIntegerTy(8) &&
          !NoFunclet.contains(AI))
        Dynamic.push_back(AI);

  // The parameter of a catch stays where the catchpad finds it.
  SmallVector<Variable, 8> Checked;
  SmallVector<AllocaInst *, 8> Others;
  for (const Variable &V : getVariables(F)) {
    std::optional<TypeSize> Size = V.AI->getAllocationSize(DL);
    bool Movable =
        !(V.Flags & VF_Catch) && Size && !Size->isScalable() &&
        Size->getFixedValue() <= INT32_MAX / 2 &&
        none_of(V.AI->users(), [](User *U) {
          return !isa<Instruction>(U) || cast<Instruction>(U)->isEHPad();
        });
    if (Movable && ((V.Flags & VF_Aggregate) || isAddressTaken(V.AI)))
      Checked.push_back(V);
    else
      Others.push_back(V.AI);
  }
  removeMarks(F);

  // The fill follows its own alloca: an SEH helper and a spilled indirect argument put other instructions before the allocas.
  Instruction *Start = getStart(F);
  for (AllocaInst *AI : Others)
    fill(AI->getNextNode(), AI);
  if (Checked.empty() && Dynamic.empty())
    return;

  // Lay out the frame. A gap between two variables guards both.
  SmallVector<Type *, 32> Fields;
  SmallVector<std::pair<uint64_t, uint64_t>, 8> Places; // offset, size
  uint64_t End = 0;
  Align FrameAlign(16);
  auto AddGap = [&](uint64_t To) {
    for (; To - End >= 4; End += 4)
      Fields.push_back(Int32Ty);
    for (; End != To; ++End)
      Fields.push_back(Int8Ty);
  };
  auto AddVariable = [&](Type *Ty, uint64_t Size, Align A) {
    AddGap(alignTo(End + 4, A));
    Places.push_back({End, Size});
    Fields.push_back(Ty);
    End += Size;
    FrameAlign = std::max(FrameAlign, A);
  };
  for (const Variable &V : Checked) {
    Type *Ty = V.AI->getAllocatedType();
    uint64_t Size = V.AI->getAllocationSize(DL)->getFixedValue();
    if (DL.getTypeAllocSize(Ty).getFixedValue() != Size)
      Ty = ArrayType::get(Int8Ty, Size);
    AddVariable(Ty, Size, V.AI->getAlign());
  }
  if (!Dynamic.empty())
    AddVariable(PtrTy, DL.getPointerSize(), DL.getPointerABIAlignment(0));
  AddGap(alignTo(End + 4, 8));
  auto *FrameTy = StructType::get(Ctx, Fields, /*isPacked=*/true);

  IRBuilder<> B(&F.getEntryBlock().front());
  B.SetCurrentDebugLocation(DebugLoc());
  AllocaInst *Frame = B.CreateAlloca(FrameTy, nullptr, "rtc.frame");
  Frame->setAlignment(FrameAlign);
  fill(Start, Frame);
  auto ListHead = [&](IRBuilder<> &B) {
    return B.CreateConstInBoundsGEP1_64(Int8Ty, Frame, Places.back().first,
                                        "rtc.alloca.list");
  };
  if (!Dynamic.empty()) {
    B.SetInsertPoint(Start);
    B.SetCurrentDebugLocation(DebugLoc());
    B.CreateStore(ConstantPointerNull::get(PtrTy), ListHead(B));
  }

  DIBuilder DIB(M, /*AllowUnresolved=*/false);
  // The variables that outlined SEH helpers use escape as the frame.
  if (IntrinsicInst *Escape = getLocalEscape(F)) {
    ArrayRef<CallInst *> FnRecovers;
    if (auto It = Recovers.find(&F); It != Recovers.end())
      FnRecovers = It->second;
    for (auto [V, Place] : zip(Checked, Places))
      for (CallInst *R : getRecovers(V.AI, Escape, FnRecovers)) {
        IRBuilder<> HB(&*std::next(R->getIterator()));
        auto *Address = cast<Instruction>(
            HB.CreateConstInBoundsGEP1_64(Int8Ty, R, Place.first));
        R->replaceUsesWithIf(Address,
                             [&](Use &U) { return U.getUser() != Address; });
        Address->takeName(R);
        replaceDbgDeclare(R, R, DIB, DIExpression::ApplyOffset, Place.first);
      }
    for (Use &Arg : Escape->args())
      if (any_of(Checked, [&](const Variable &V) {
            return Arg->stripPointerCasts() == V.AI;
          }))
        Arg.set(Frame);
  }

  for (auto [V, Place] : zip(Checked, Places))
    replaceVariable(V.AI, Frame, Place.first, DIB);

  if (!Dynamic.empty()) {
    FunctionCallee AllocaHelper = M.getOrInsertFunction(
        "_RTC_AllocaHelper",
        FunctionType::get(Type::getVoidTy(Ctx), {PtrTy, Int64Ty, PtrTy},
                          false));
    for (AllocaInst *AI : Dynamic) {
      IRBuilder<> AB(AI);
      Value *Size =
          AB.CreateAdd(AB.CreateZExtOrTrunc(AI->getArraySize(), Int64Ty),
                       AB.getInt64(AllocaExtra));
      AllocaInst *Block = AB.CreateAlloca(Int8Ty, Size, "rtc.alloca");
      Block->setAlignment(std::max(AI->getAlign(), Align(16)));
      AB.CreateCall(AllocaHelper, {Block, Size, ListHead(AB)}, getBundles(AI))
          ->setDoesNotThrow();
      Value *Memory =
          AB.CreateConstInBoundsGEP1_64(Int8Ty, Block, AllocaHeader);
      Memory->takeName(AI);
      AI->replaceAllUsesWith(Memory);
      AI->eraseFromParent();
    }
  }

  // The table: { i32 offset, i32 size, char *name } for each variable, the last
  // one first, and { i32 count, table }.
  auto *DescTy = StructType::get(Ctx, {Int32Ty, Int32Ty, PtrTy});
  SmallVector<Constant *, 8> Descs;
  for (unsigned I = Places.size(); I-- != 0;) {
    StringRef Name = I < Checked.size() ? Checked[I].Name : "__$AllocaPad$";
    Descs.push_back(ConstantStruct::get(
        DescTy, {ConstantInt::get(Int32Ty, Places[I].first),
                 ConstantInt::get(Int32Ty, Places[I].second),
                 createName(F, Name)}));
  }
  GlobalVariable *Table = createConstant(
      F, ConstantArray::get(ArrayType::get(DescTy, Descs.size()), Descs),
      "$rtcVarDesc");
  GlobalVariable *FrameData = createConstant(
      F,
      ConstantStruct::get(StructType::get(Ctx, {Int32Ty, PtrTy}),
                          {ConstantInt::get(Int32Ty, Descs.size()), Table}),
      "$rtcFrameData");

  // Check at each return; an exception leaves without a check.
  FunctionCallee Check =
      Dynamic.empty()
          ? M.getOrInsertFunction("_RTC_CheckStackVars",
                                  FunctionType::get(Type::getVoidTy(Ctx),
                                                    {PtrTy, PtrTy}, false))
          : M.getOrInsertFunction(
                "_RTC_CheckStackVars2",
                FunctionType::get(Type::getVoidTy(Ctx), {PtrTy, PtrTy, PtrTy},
                                  false));
  for (BasicBlock &BB : F) {
    auto *Ret = dyn_cast<ReturnInst>(BB.getTerminator());
    if (!Ret || BB.getTerminatingMustTailCall())
      continue;
    IRBuilder<> RB(Ret);
    if (!Ret->getDebugLoc())
      if (DISubprogram *SP = F.getSubprogram())
        RB.SetCurrentDebugLocation(DILocation::get(Ctx, 0, 0, SP));
    SmallVector<Value *, 3> Args{Frame, FrameData};
    if (!Dynamic.empty())
      Args.push_back(RB.CreateLoad(PtrTy, ListHead(RB)));
    RB.CreateCall(Check, Args)->setDoesNotThrow();
  }
}

//===----------------------------------------------------------------------===//

void RuntimeChecks::removeMarks(Function &F) {
  for (Instruction &I : make_early_inc_range(instructions(F))) {
    if (isMark(I, UseMD) || isMark(I, AddrMD) || isMark(I, ScopeMD)) {
      I.eraseFromParent();
      continue;
    }
    if (I.hasMetadata(ReadMD))
      I.setMetadata(ReadMD, nullptr);
  }
}

void RuntimeChecks::addInitializer(StringRef Name, StringRef Section) {
  std::string GVName = (Name + Section).str();
  if (M.getNamedValue(GVName))
    return;
  FunctionCallee Fn = M.getOrInsertFunction(
      Name, FunctionType::get(Type::getVoidTy(Ctx), false));
  auto *GV = new GlobalVariable(M, PtrTy, /*isConstant=*/true,
                                GlobalValue::InternalLinkage,
                                cast<Constant>(Fn.getCallee()), GVName);
  GV->setSection(Section);
  GV->setAlignment(Align(8));
  GV->setComdat(M.getOrInsertComdat(GVName));
  appendToCompilerUsed(M, {GV});
}

bool RuntimeChecks::run() {
  SmallVector<Function *, 16> Marked, Functions;
  for (Function &F : M) {
    if (F.isDeclaration() || !F.hasFnAttribute(FnAttr))
      continue;
    Marked.push_back(&F);
    if (!F.hasAvailableExternallyLinkage() &&
        !F.hasFnAttribute(Attribute::Naked))
      Functions.push_back(&F);
  }
  if (Marked.empty())
    return false;

  if (Function *LR =
          Intrinsic::getDeclarationIfExists(&M, Intrinsic::localrecover))
    for (User *U : LR->users())
      if (auto *CI = dyn_cast<CallInst>(U))
        if (auto *Owner =
                dyn_cast<Function>(CI->getArgOperand(0)->stripPointerCasts()))
          Recovers[Owner].push_back(CI);

  auto Has = [](Function *F, char Kind) {
    return F->getFnAttribute(FnAttr).getValueAsString().contains(Kind);
  };
  for (Function *F : Functions)
    recordFunclets(*F);
  // The marks in an SEH helper belong to its parent as well: look at all of
  // them before the first are removed.
  for (Function *F : Functions)
    if (Has(F, 'u'))
      checkUninitialized(*F);
  for (Function *F : Functions)
    // The frame of a coroutine is not its stack frame, and does not stay there.
    if (Has(F, 's') && !F->isPresplitCoroutine())
      checkStack(*F);
  for (Function *F : Marked) {
    removeMarks(*F);
    for (Instruction &I : instructions(*F))
      if (isa<AllocaInst>(I)) {
        I.setMetadata(VarMD, nullptr);
        I.setMetadata(AllocaMD, nullptr);
      }
  }
  if (Function *FakeUse =
          Intrinsic::getDeclarationIfExists(&M, Intrinsic::fake_use))
    if (FakeUse->use_empty())
      FakeUse->eraseFromParent();

  if (!Functions.empty()) {
    addInitializer("_RTC_InitBase", ".rtc$IMZ");
    addInitializer("_RTC_Shutdown", ".rtc$TMZ");
  }
  return true;
}

PreservedAnalyses MSVCRuntimeChecksPass::run(Module &M,
                                             ModuleAnalysisManager &) {
  return RuntimeChecks(M).run() ? PreservedAnalyses::none()
                                : PreservedAnalyses::all();
}
