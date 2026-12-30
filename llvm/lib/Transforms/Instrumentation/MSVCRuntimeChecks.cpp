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
// /RTCu: a variable that is read where it may have no value yet gets a flag
//   of 64-bit words with one bit per kind of read, cleared at the entry of
//   its block, set by what assigns the bytes the read needs and where its
//   address is taken, and tested by each of its doubtful reads
//   (_RTC_UninitUse): a member needs all of its bytes, a record that is
//   copied needs one assigned byte in it.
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
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Operator.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"
#include <set>

using namespace llvm;

#define DEBUG_TYPE "msvc-runtime-checks"

static constexpr StringLiteral FnAttr = "msvc-rtc";
static constexpr StringLiteral VarMD = "msvc.rtc.var";
static constexpr StringLiteral AllocaMD = "msvc.rtc.alloca";
static constexpr StringLiteral UseMD = "msvc.rtc.use";
static constexpr StringLiteral AddrMD = "msvc.rtc.addr";
static constexpr StringLiteral ScopeMD = "msvc.rtc.scope";
static constexpr StringLiteral ReadMD = "msvc.rtc.read";
static constexpr StringLiteral BitsMD = "msvc.rtc.bits";
static constexpr StringLiteral SRetMD = "msvc.rtc.sret";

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

/// One access to a variable.
struct Access {
  Instruction *I;
  Value *Root;
  uint64_t Off, Len; // the bytes of the variable, from its Root
  bool Whole;        // Off and Len are not known: all of the variable
  bool Aggregate;    // a read of a record: cl reports when nothing in it is assigned
  bool BitField;     // a read of a bit-field, which cl checks only before its first assignment
};

struct VariableUses {
  SmallVector<Access, 8> Reads;
  SmallVector<Access, 8> Defs; // assigned at this instruction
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
  bool collectUses(Value *Root, uint64_t Size, VariableUses &Uses);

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
      if (!isMark(I, UseMD) && !I.hasMetadata(AllocaMD) &&
          !I.hasMetadata(ReadMD))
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

/// The constant byte offset of the address \p P in the variable at \p Root.
static bool offsetInVariable(const Value *P, const Value *Root,
                             const DataLayout &DL, uint64_t &Off) {
  Off = 0;
  while (P != Root) {
    // stripPointerCasts drops a GEP with all-zero indices: the first member.
    while (isa<BitCastOperator, AddrSpaceCastOperator>(P))
      P = cast<Operator>(P)->getOperand(0);
    auto *G = dyn_cast<GEPOperator>(P);
    if (!G)
      return false;
    APInt Delta(DL.getIndexSizeInBits(G->getPointerAddressSpace()), 0);
    if (!G->accumulateConstantOffset(DL, Delta) || Delta.isNegative())
      return false;
    Off += Delta.getZExtValue();
    P = G->getPointerOperand();
  }
  return true;
}

/// Collect what happens to the variable at \p Root, of \p Size bytes, in its
/// function. Whatever is not known to leave it alone assigns it. Returns false
/// for a variable that cannot be followed.
bool RuntimeChecks::collectUses(Value *Root, uint64_t Size,
                                VariableUses &Uses) {
  auto Whole = [&]() {
    return Access{nullptr, Root, 0, Size, true, false, false};
  };
  auto Range = [&](Instruction *I, const Value *Addr, uint64_t Len) {
    Access A = Whole();
    A.I = I;
    uint64_t Off;
    if (Len <= Size && offsetInVariable(Addr, Root, DL, Off) &&
        Off <= Size - Len) {
      A.Off = Off;
      A.Len = Len;
      A.Whole = false;
    }
    return A;
  };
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
      if (auto *II = dyn_cast<IntrinsicInst>(I)) {
        if (II->getIntrinsicID() == Intrinsic::fake_use) {
          if (II->hasMetadata(ReadMD))
            Uses.Reads.push_back(
                {I, Root, 0, Size, false, true, false});
          else if (II->hasMetadata(AddrMD))
            Uses.Defs.push_back({I, Root, 0, Size, true, false, false});
          continue;
        }
        if (II->isLifetimeStartOrEnd() ||
            II->getIntrinsicID() == Intrinsic::localescape)
          continue;
        if (auto *MT = dyn_cast<MemTransferInst>(II)) {
          // A copy assigns what it fills into the variable and reads what it takes out of it.
          if (MT->getRawDest() == P) {
            auto *N = dyn_cast<ConstantInt>(MT->getLength());
            Access D = Whole();
            if (N)
              D = Range(I, P, N->getZExtValue());
            D.I = I;
            Uses.Defs.push_back(D);
          } else if (MT->getRawSource() == P && MT->hasMetadata(ReadMD)) {
            auto *N = dyn_cast<ConstantInt>(MT->getLength());
            Access R = Whole();
            if (N)
              R = Range(I, P, N->getZExtValue());
            R.I = I;
            R.Aggregate = true;
            Uses.Reads.push_back(R);
          } else if (MT->getRawSource() == P) {
            Access A = Whole();
            A.I = I;
            Uses.Defs.push_back(A);
          }
          continue;
        }
        if (auto *MS = dyn_cast<MemSetInst>(II)) {
          if (MS->getRawDest() == P) {
            auto *N = dyn_cast<ConstantInt>(MS->getLength());
            Access D = Whole();
            if (N)
              D = Range(I, P, N->getZExtValue());
            D.I = I;
            Uses.Defs.push_back(D);
          }
          continue;
        }
        Access A = Whole();
        A.I = I;
        Uses.Defs.push_back(A);
        continue;
      }
      MDNode *Read = I->getMetadata(ReadMD);
      if (auto *LI = dyn_cast<LoadInst>(I)) {
        TypeSize S = DL.getTypeStoreSize(LI->getType());
        // A load that is no read cl knows (of a store to a bit-field) assigns what it loads.
        if (!Read || S.isScalable()) {
          Access D = Whole();
          if (!Read && !S.isScalable())
            D = Range(I, P, S.getFixedValue());
          D.I = I;
          Uses.Defs.push_back(D);
          continue;
        }
        Access R = Range(I, P, S.getFixedValue());
        if (Read->getNumOperands()) {
          R = Range(I, P, mdconst::extract<ConstantInt>(Read->getOperand(0))
                             ->getZExtValue());
          R.Aggregate = true;
        }
        R.BitField = I->hasMetadata(BitsMD);
        Uses.Reads.push_back(R);
        continue;
      }
      if (auto *SI = dyn_cast<StoreInst>(I)) {
        if (SI->getPointerOperand() != P ||
            SI->getValueOperand()->getType()->isScalableTy())
          Uses.Defs.push_back({I, Root, 0, Size, true, false, false});
        else {
          Access D = Range(
              I, P,
              DL.getTypeStoreSize(SI->getValueOperand()->getType())
                  .getFixedValue());
          D.BitField = I->hasMetadata(BitsMD);
          Uses.Defs.push_back(D);
        }
        continue;
      }
      if (auto *PN = dyn_cast<PHINode>(I)) {
        if (!isOnlyRead(PN))
          for (unsigned K = 0, E = PN->getNumIncomingValues(); K != E; ++K)
            if (PN->getIncomingValue(K) == P) {
              Access A = Whole();
              A.I = PN->getIncomingBlock(K)->getTerminator();
              Uses.Defs.push_back(A);
            }
        continue;
      }
      if (isa<SelectInst>(I) && isOnlyRead(I))
        continue;
      if (isa<GetElementPtrInst, BitCastInst, AddrSpaceCastInst>(I)) {
        Worklist.push_back(I);
        continue;
      }
      Access A = Whole();
      A.I = I;
      Uses.Defs.push_back(A);
    }
  }
  return true;
}

/// Whether the assignment \p D makes the read \p R silent for certain.
static bool defSilences(const Access &R, const Access &D) {
  if (D.Whole)
    return true;
  if (R.Whole)
    return false;
  if (R.Aggregate)
    return D.Off < R.Off + R.Len && R.Off < D.Off + D.Len;
  return D.Off <= R.Off && D.Off + D.Len >= R.Off + R.Len;
}

/// Whether the read \p R can be reached from one of \p Starts without an
/// assignment that makes it silent.
static bool reachesRead(ArrayRef<BasicBlock::iterator> Starts,
                        const Access &R, ArrayRef<Access> Defs) {
  SmallVector<BasicBlock::iterator, 16> Worklist(Starts);
  SmallPtrSet<BasicBlock *, 16> Visited;
  while (!Worklist.empty()) {
    BasicBlock::iterator It = Worklist.pop_back_val();
    BasicBlock *BB = It->getParent();
    bool Assigned = false;
    for (BasicBlock::iterator E = BB->end(); It != E; ++It) {
      if (&*It == R.I)
        return true;
      if (any_of(Defs, [&](const Access &D) {
            return D.I == &*It && defSilences(R, D);
          })) {
        Assigned = true;
        break;
      }
    }
    if (Assigned)
      continue;
    for (BasicBlock *S : successors(BB))
      if (Visited.insert(S).second)
        Worklist.push_back(S->begin());
  }
  return false;
}

/// One bit of a flag of /RTCu: a range of the variable, and what it needs.
struct ReadKind {
  uint64_t Off, Len;
  bool Any; // one assigned byte in the range is enough
  bool operator==(const ReadKind &O) const {
    return Off == O.Off && Len == O.Len && Any == O.Any;
  }
};

/// A flag of /RTCu: 64-bit words with the bits of the kinds of read.
struct FlagWords {
  Value *Ptr;
  unsigned Count;
  ArrayRef<ReadKind> Kinds;
};

/// The bits of the flag \p F that are set: one word each.
static SmallVector<uint64_t, 1> allFlagMasks(const FlagWords &F) {
  return SmallVector<uint64_t, 1>(F.Count, ~uint64_t(0));
}

/// Sets the bits of \p Masks of the flag \p F to \p On.
static void setFlagBits(IRBuilderBase &B, Type *Int64Ty, const FlagWords &F,
                        ArrayRef<uint64_t> Masks, bool On) {
  for (auto [W, Mask] : enumerate(Masks)) {
    if (!Mask)
      continue;
    Value *Word = F.Count == 1 ? F.Ptr
                               : B.CreateConstInBoundsGEP1_64(Int64Ty, F.Ptr, W,
                                                              "rtc.flag.word");
    uint64_t All = ~uint64_t(0);
    if (Mask == All)
      B.CreateStore(B.getInt64(On ? All : 0), Word);
    else if (On)
      B.CreateStore(B.CreateOr(B.CreateLoad(Int64Ty, Word), Mask), Word);
    else
      B.CreateStore(
          B.CreateAnd(B.CreateLoad(Int64Ty, Word), All & ~Mask), Word);
  }
}

/// Whether the assignment \p D sets the bit of the kind \p R.
static bool setsKind(const ReadKind &R, const Access &D) {
  if (D.Whole)
    return true;
  if (R.Any)
    return D.Off < R.Off + R.Len && R.Off < D.Off + D.Len;
  return D.Off <= R.Off && D.Off + D.Len >= R.Off + R.Len;
}

/// The bits of the flag \p F that the assignment \p D sets, one word each.
static SmallVector<uint64_t, 1> defMasks(const FlagWords &F, const Access &D) {
  SmallVector<uint64_t, 1> Masks(F.Count, uint64_t(0));
  for (auto [K, R] : enumerate(F.Kinds))
    if (setsKind(R, D))
      Masks[K / 64] |= uint64_t(1) << (K % 64);
  return Masks;
}

/// Whether one of the bits of \p Masks of the flag \p F is set.
static Value *anyFlagBitSet(IRBuilderBase &B, Type *Int64Ty,
                            const FlagWords &F, ArrayRef<uint64_t> Masks) {
  Value *Any = nullptr;
  for (auto [W, Mask] : enumerate(Masks)) {
    if (!Mask)
      continue;
    Value *Word = F.Count == 1 ? F.Ptr
                               : B.CreateConstInBoundsGEP1_64(Int64Ty, F.Ptr, W,
                                                              "rtc.flag.word");
    Value *Set = B.CreateAnd(B.CreateLoad(Int64Ty, Word), Mask);
    Any = Any ? B.CreateOr(Any, Set) : Set;
  }
  return Any ? B.CreateICmpNE(Any, B.getInt64(0)) : B.getTrue();
}

/// Whether each of the bits of \p Masks of the flag \p F is set.
static Value *allFlagBitsSet(IRBuilderBase &B, Type *Int64Ty,
                             const FlagWords &F, ArrayRef<uint64_t> Masks) {
  Value *All = nullptr;
  for (auto [W, Mask] : enumerate(Masks)) {
    if (!Mask)
      continue;
    Value *Word = F.Count == 1 ? F.Ptr
                               : B.CreateConstInBoundsGEP1_64(Int64Ty, F.Ptr, W,
                                                              "rtc.flag.word");
    Value *Set = B.CreateICmpEQ(B.CreateAnd(B.CreateLoad(Int64Ty, Word), Mask),
                                B.getInt64(Mask));
    All = All ? B.CreateAnd(All, Set) : Set;
  }
  return All ? All : B.getTrue();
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

  SmallVector<Instruction *, 4> ReturnsTwice;
  for (Instruction &I : instructions(F))
    if (auto *CB = dyn_cast<CallBase>(&I))
      if (CB->hasFnAttr(Attribute::ReturnsTwice))
        ReturnsTwice.push_back(&I);

  // A variable built in the return slot: !{name, scope, size}.
  SmallVector<std::pair<Value *, MDNode *>, 8> SlotMarks;
  for (Instruction &I : instructions(F))
    if (isMark(I, SRetMD))
      SlotMarks.emplace_back(cast<CallBase>(I).getArgOperand(0),
                       I.getMetadata(SRetMD));

  // Decide on all variables before the first change.
  struct DoubtfulRead {
    Access R;
    SmallVector<uint64_t, 1> Masks; // the bits of the flag that its check reads
  };
  struct CheckedVariable {
    StringRef Name;
    MDNode *Scope; // null: the function
    bool HasScope;
    uint64_t Size;
    Value *Root;
    SmallVector<CallInst *, 4> HelperRoots;
    VariableUses Uses;
    SmallVector<DoubtfulRead, 4> Doubtful;
    SmallVector<ReadKind, 4> Kinds;
  };
  SmallVector<CheckedVariable, 4> Checked;
  auto Examine = [&](StringRef Name, MDNode *Scope, uint64_t Size,
                     Value *Root, SmallVector<CallInst *, 4> HelperRoots) {
    CheckedVariable C;
    C.Name = Name;
    C.Scope = Scope;
    C.HasScope = Scope && Scopes.contains(Scope);
    C.Size = Size;
    C.Root = Root;
    C.HelperRoots = std::move(HelperRoots);
    if (!Size)
      return;
    // The block of the variable is never entered (a switch body): cl never reports it.
    if (Scope && !C.HasScope)
      return;
    if (!collectUses(Root, Size, C.Uses) ||
        !all_of(C.HelperRoots,
                [&](CallInst *R) { return collectUses(R, Size, C.Uses); }))
      return;
    if (C.Uses.Reads.empty())
      return;
    SmallVector<Access, 8> Stops(C.Uses.Defs);
    // After setjmp the variable may have been assigned on the way back.
    for (Instruction *I : ReturnsTwice)
      Stops.push_back({I, Root, 0, Size, true, false, false});
    for (const Access &R : C.Uses.Reads) {
      if (R.BitField || R.Aggregate)
        if (any_of(Stops, [&](const Access &D) {
              return D.BitField && D.I->getFunction() == R.I->getFunction() &&
                     D.I->comesBefore(R.I) &&
                     (R.Whole ||
                      (D.Off < R.Off + R.Len && R.Off < D.Off + D.Len));
            }))
          continue;
      SmallVector<BasicBlock::iterator, 4> Starts;
      if (R.I->getFunction() != &F)
        Starts.push_back(R.I->getFunction()->getEntryBlock().begin());
      else if (C.HasScope)
        for (Instruction *I : Scopes.lookup(C.Scope))
          Starts.push_back(std::next(I->getIterator()));
      else
        Starts.push_back(F.getEntryBlock().begin());
      if (reachesRead(Starts, R, Stops))
        C.Doubtful.push_back({R, {}});
    }
    if (C.Doubtful.empty())
      return;
    // A record needs one assigned byte of it, a member all of its bytes.
    // The range of a member is cut where an assignment in it begins or ends.
    SmallVector<SmallVector<ReadKind, 4>, 4> Pieces(C.Doubtful.size());
    for (auto [N, D] : enumerate(C.Doubtful)) {
      const Access &R = D.R;
      if (R.Whole || R.Aggregate) {
        Pieces[N].push_back({R.Off, R.Len, true});
        continue;
      }
      SmallVector<uint64_t, 8> Cuts{R.Off, R.Off + R.Len};
      for (const Access &A : C.Uses.Defs)
        if (!A.Whole && A.Off < R.Off + R.Len && R.Off < A.Off + A.Len) {
          if (A.Off > R.Off)
            Cuts.push_back(A.Off);
          if (A.Off + A.Len < R.Off + R.Len)
            Cuts.push_back(A.Off + A.Len);
        }
      llvm::sort(Cuts);
      Cuts.erase(llvm::unique(Cuts), Cuts.end());
      for (unsigned I = 1, E = Cuts.size(); I != E; ++I)
        Pieces[N].push_back({Cuts[I - 1], Cuts[I] - Cuts[I - 1], false});
    }
    for (const auto &P : Pieces)
      for (const ReadKind &K : P)
        if (!is_contained(C.Kinds, K))
          C.Kinds.push_back(K);
    llvm::sort(C.Kinds, [](const ReadKind &A, const ReadKind &B) {
      return std::tie(A.Off, A.Len, A.Any) < std::tie(B.Off, B.Len, B.Any);
    });
    for (auto [N, D] : enumerate(C.Doubtful)) {
      D.Masks.assign((C.Kinds.size() + 63) / 64, uint64_t(0));
      for (const ReadKind &K : Pieces[N]) {
        auto It = llvm::find(C.Kinds, K);
        D.Masks[(It - C.Kinds.begin()) / 64] |=
            uint64_t(1) << ((It - C.Kinds.begin()) % 64);
      }
    }
    Checked.push_back(std::move(C));
  };
  for (const Variable &V : getVariables(F)) {
    if (!(V.Flags & VF_Uninit))
      continue;
    auto Size = V.AI->getAllocationSize(DL);
    if (!Size || Size->isScalable())
      continue;
    Examine(V.Name, V.Scope, Size->getFixedValue(), V.AI,
            getRecovers(V.AI, Escape, FnRecovers));
  }
  for (auto [Arg, MD] : SlotMarks)
    Examine(cast<MDString>(MD->getOperand(0))->getString(),
            cast_or_null<MDNode>(MD->getOperand(1).get()),
            mdconst::extract<ConstantInt>(MD->getOperand(2))->getZExtValue(),
            Arg, {});
  if (Checked.empty())
    return;

  Instruction *Start = getStart(F);
  SmallVector<Value *, 8> EscapeArgs;
  if (Escape)
    append_range(EscapeArgs, Escape->args());
  // The flags by the root they belong to, and those of each function for setjmp.
  DenseMap<Value *, FlagWords> Flags;
  DenseMap<Function *, SmallVector<FlagWords, 4>> FlagsOf;

  for (CheckedVariable &C : Checked) {
    IRBuilder<> B(&F.getEntryBlock().front());
    B.SetCurrentDebugLocation(DebugLoc());
    FlagWords Fw{nullptr, unsigned(C.Kinds.size() + 63) / 64, C.Kinds};
    Fw.Ptr = B.CreateAlloca(ArrayType::get(Int64Ty, Fw.Count), nullptr,
                            C.Name + ".rtc.assigned");
    cast<AllocaInst>(Fw.Ptr)->setAlignment(Align(8));
    // The flag of a block starts set and is cleared where the block is entered: a jump around it is no report.
    B.SetInsertPoint(Start);
    B.SetCurrentDebugLocation(DebugLoc());
    setFlagBits(B, Int64Ty, Fw, allFlagMasks(Fw), C.HasScope);
    if (C.HasScope)
      for (Instruction *I : Scopes.lookup(C.Scope)) {
        IRBuilder<> SB(I);
        SB.SetCurrentDebugLocation(DebugLoc());
        setFlagBits(SB, Int64Ty, Fw, allFlagMasks(Fw), false);
      }
    Flags[C.Root] = Fw;
    FlagsOf[&F].push_back(Fw);

    if (!C.HelperRoots.empty()) {
      unsigned Index = EscapeArgs.size();
      EscapeArgs.push_back(Fw.Ptr);
      for (CallInst *R : C.HelperRoots) {
        IRBuilder<> HB(&*std::next(R->getIterator()));
        HB.SetCurrentDebugLocation(DebugLoc());
        FlagWords Hw{HB.CreateCall(R->getCalledFunction(),
                                  {R->getArgOperand(0), R->getArgOperand(1),
                                   HB.getInt32(Index)},
                                  (C.Name + ".rtc.assigned").str()),
                     Fw.Count, C.Kinds};
        Flags[R] = Hw;
        FlagsOf[R->getFunction()].push_back(Hw);
      }
    }
    std::set<std::pair<Instruction *, Value *>> Stored;
    for (const Access &D : C.Uses.Defs)
      if (Stored.insert({D.I, D.Root}).second) {
        IRBuilder<> DB(D.I);
        DB.SetCurrentDebugLocation(DebugLoc());
        FlagWords DW = Flags.lookup(D.Root);
        setFlagBits(DB, Int64Ty, DW, defMasks(DW, D), true);
      }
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
    for (const DoubtfulRead &D : C.Doubtful) {
      const Access &R = D.R;
      if (NoFunclet.contains(R.I))
        continue;
      GlobalVariable *&Name = Names[R.I->getFunction()];
      if (!Name)
        Name = createName(*R.I->getFunction(), C.Name);
      IRBuilder<> B(R.I);
      FlagWords Fw = Flags.lookup(R.Root);
      // A copied record needs one assigned byte; a member needs all of them.
      bool Any = R.Whole || R.Aggregate;
      Value *Unassigned;
      if (D.Masks.size() == 1) {
        uint64_t Mask = D.Masks[0];
        Value *Bits = B.CreateAnd(B.CreateLoad(Int64Ty, Fw.Ptr), Mask);
        Unassigned = Any ? B.CreateICmpEQ(Bits, B.getInt64(0))
                         : B.CreateICmpNE(Bits, B.getInt64(Mask));
      } else if (Any) {
        Unassigned =
            B.CreateNot(anyFlagBitSet(B, Int64Ty, Fw, D.Masks));
      } else {
        Unassigned = B.CreateNot(allFlagBitsSet(B, Int64Ty, Fw, D.Masks));
      }
      Instruction *Then =
          SplitBlockAndInsertIfThen(Unassigned, R.I, /*Unreachable=*/false);
      B.SetInsertPoint(Then);
      B.SetCurrentDebugLocation(R.I->getDebugLoc());
      B.CreateCall(UninitUse, {Name}, getBundles(R.I))->setDoesNotThrow();
    }
  }
  for (Instruction *I : ReturnsTwice) {
    IRBuilder<> B(I);
    B.SetCurrentDebugLocation(DebugLoc());
    for (const FlagWords &Fw : FlagsOf.lookup(&F))
      setFlagBits(B, Int64Ty, Fw, allFlagMasks(Fw), true);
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
  // Up to MaxInlineFill bytes the fill is stores only.
  uint64_t Bytes = Size->getFixedValue();
  if (Bytes <= MaxInlineFill) {
    B.CreateMemSetInline(AI, AI->getAlign(), B.getInt8(FillByte),
                         B.getInt64(Bytes));
    return;
  }
  // A call of memset would be a new external under /NODEFAULTLIB, and an endless one in a memset of the program.
  // Outputs too: rep stosb writes them; a value must not live in one across it.
  InlineAsm *Fill = InlineAsm::get(
      FunctionType::get(StructType::get(Ctx, {Int64Ty, Int64Ty, Int64Ty}),
                        {Int64Ty, Int64Ty, PtrTy}, false),
      "rep stosb",
      "={rax},={rcx},={rdi},{rax},{rcx},{rdi},~{memory},~{dirflag},~{fpsr},~{flags}",
      /*hasSideEffects=*/true);
  uint64_t Byte = FillByte;
  B.CreateCall(Fill, {B.getInt64(Byte * 0x0101010101010101ULL),
                      B.getInt64(Bytes), AI});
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

  // The fill follows its own alloca: other instructions can come before the last allocas.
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
    if (isMark(I, UseMD) || isMark(I, AddrMD) || isMark(I, ScopeMD) ||
        isMark(I, SRetMD) || isMark(I, ReadMD)) {
      I.eraseFromParent();
      continue;
    }
    if (I.hasMetadata(ReadMD))
      I.setMetadata(ReadMD, nullptr);
    if (I.hasMetadata(BitsMD))
      I.setMetadata(BitsMD, nullptr);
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
