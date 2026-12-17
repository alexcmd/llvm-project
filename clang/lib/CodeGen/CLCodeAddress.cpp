//===--- CLCodeAddress.cpp - Marker for cl's C7035 ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "CLCodeAddress.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PassManager.h"
#include "llvm/Passes/OptimizationLevel.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/ModRef.h"

using namespace clang;
using namespace clang::CodeGen;
using namespace llvm;

// CL-IDENTITY(MM-PREFETCH-HINT): cl emits the prefetch instructions whatever
// the target features (PREFETCHT0 with /arch:IA32, PREFETCHW without PRFCHW,
// PREFETCHIT* without PREFETCHI); llvm.prefetch would drop them or lower them
// to PREFETCHT0, so they are emitted as asm. The asm only reads *Address and
// has a side effect, like llvm.prefetch, so it is no compiler barrier.
// A label address (&&l) as an "*m" operand asserts in the X86 asm printer,
// so it goes through a register.
CallInst *clang::CodeGen::emitX86PrefetchAsm(IRBuilderBase &B,
                                             StringRef Mnemonic,
                                             Value *Address) {
  bool InReg = isa<BlockAddress>(Address->stripPointerCasts());
  llvm::FunctionType *FTy =
      llvm::FunctionType::get(B.getVoidTy(), {Address->getType()}, false);
  InlineAsm *IA = InlineAsm::get(
      FTy, (Mnemonic + (InReg ? " ($0)" : " $0")).str(), InReg ? "r" : "*m",
      /*hasSideEffects=*/true);
  CallInst *CI = B.CreateCall(IA, {Address});
  LLVMContext &Ctx = B.getContext();
  if (!InReg)
    CI->addParamAttr(
        0, Attribute::get(Ctx, Attribute::ElementType, B.getInt8Ty()));
  CI->addParamAttr(0, Attribute::ReadOnly);
  CI->addParamAttr(0, Attribute::getWithCaptureInfo(Ctx, CaptureInfo::none()));
  CI->setMemoryEffects(MemoryEffects::argMemOnly(ModRefInfo::Ref) |
                       MemoryEffects::inaccessibleMemOnly());
  CI->setDoesNotThrow();
  return CI;
}

bool clang::CodeGen::isCLCodeAddress(const Value *Address) {
  const auto *Fn = dyn_cast<Function>(Address->stripPointerCasts());
  return Fn && !Fn->hasDLLImportStorageClass();
}

CallInst *clang::CodeGen::emitCLCodeAddressMarker(IRBuilderBase &B, llvm::Module &M,
                                                  Value *Address, unsigned Hint,
                                                  uint64_t Loc) {
  llvm::FunctionType *FTy = llvm::FunctionType::get(
      B.getVoidTy(), {Address->getType(), B.getInt32Ty()}, false);
  Function *Marker = M.getFunction(CLCodeAddressMarker);
  if (!Marker) {
    Marker = Function::Create(FTy, GlobalValue::ExternalLinkage,
                              CLCodeAddressMarker, M);
    Marker->addFnAttr("dontcall-error", "Code address required");
  }
  CallInst *CI = B.CreateCall(FTy, Marker, {Address, B.getInt32(Hint)});
  CI->setMemoryEffects(MemoryEffects::argMemOnly(ModRefInfo::Ref) |
                       MemoryEffects::inaccessibleMemOnly());
  CI->setDoesNotThrow();
  // Two calls in the source are two reports.
  CI->addFnAttr(Attribute::NoMerge);
  CI->setMetadata(
      "srcloc",
      MDNode::get(B.getContext(), {ConstantAsMetadata::get(B.getInt64(Loc))}));
  return CI;
}

/// The marker call \p U stands for, or null.
static CallInst *getMarkerCall(User *U, const Function *Marker) {
  auto *CI = dyn_cast<CallInst>(U);
  return CI && CI->getCalledOperand() == Marker ? CI : nullptr;
}

namespace {
struct CLCodeAddressResolvePass : PassInfoMixin<CLCodeAddressResolvePass> {
  PreservedAnalyses run(llvm::Module &M, ModuleAnalysisManager &) {
    Function *Marker = M.getFunction(CLCodeAddressMarker);
    if (!Marker)
      return PreservedAnalyses::all();
    bool Changed = false;
    for (User *U : make_early_inc_range(Marker->users())) {
      CallInst *CI = getMarkerCall(U, Marker);
      if (!CI || !isCLCodeAddress(CI->getArgOperand(0)))
        continue;
      bool IsT0 = cast<ConstantInt>(CI->getArgOperand(1))->equalsInt(7);
      IRBuilder<> B(CI);
      emitX86PrefetchAsm(B, IsT0 ? "prefetchit0" : "prefetchit1",
                         CI->getArgOperand(0));
      CI->eraseFromParent();
      Changed = true;
    }
    return Changed ? PreservedAnalyses::none() : PreservedAnalyses::all();
  }
};

struct CLCodeAddressLoopPass : PassInfoMixin<CLCodeAddressLoopPass> {
  PreservedAnalyses run(Function &F, FunctionAnalysisManager &AM) {
    const Function *Marker = F.getParent()->getFunction(CLCodeAddressMarker);
    if (!Marker)
      return PreservedAnalyses::all();
    SmallVector<BasicBlock *, 4> Blocks;
    for (Instruction &I : instructions(F))
      if (getMarkerCall(&I, Marker))
        Blocks.push_back(I.getParent());
    if (Blocks.empty())
      return PreservedAnalyses::all();
    llvm::LoopInfo &LI = AM.getResult<LoopAnalysis>(F);
    for (BasicBlock *BB : Blocks)
      for (Loop *L = LI.getLoopFor(BB); L; L = L->getParentLoop())
        if (!findOptionMDForLoop(L, "llvm.loop.unroll.disable"))
          L->setLoopAlreadyUnrolled();
    return PreservedAnalyses::all(); // metadata only
  }
};
} // namespace

void clang::CodeGen::registerCLCodeAddressPasses(const llvm::Module &M,
                                                 PassBuilder &PB) {
  if (!M.getFunction(CLCodeAddressMarker))
    return;
  PB.registerPipelineEarlySimplificationEPCallback(
      [](ModulePassManager &MPM, OptimizationLevel Level, ThinOrFullLTOPhase) {
        if (Level != OptimizationLevel::O0)
          MPM.addPass(CLCodeAddressResolvePass());
      });
  PB.registerPeepholeEPCallback(
      [](FunctionPassManager &FPM, OptimizationLevel Level) {
        if (Level != OptimizationLevel::O0)
          FPM.addPass(CLCodeAddressLoopPass());
      });
}
