//===-- CodeGen/AsmPrinter/WinException.cpp - Dwarf Exception Impl ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains support for writing Win64 exception info into asm files.
//
//===----------------------------------------------------------------------===//

#include "WinException.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/Twine.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/BinaryFormat/Dwarf.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineModuleInfo.h"
#include "llvm/CodeGen/TargetFrameLowering.h"
#include "llvm/CodeGen/TargetLowering.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/CodeGen/WinEHFuncInfo.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/IR/EHPersonalities.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/Target/TargetLoweringObjectFile.h"
#include "llvm/Target/TargetMachine.h"
using namespace llvm;

static void planNoUnwindCallLabels(AsmPrinter *Asm, bool IsFH4);

WinException::WinException(AsmPrinter *A) : EHStreamer(A) {
  // MSVC's EH tables are always composed of 32-bit words. All known
  // architectures use an imagerel32 relocation to refer to symbols, except
  // 32-bit x86.
  useImageRel32 = A->TM.getTargetTriple().getArch() != Triple::x86;
  isAArch64 = Asm->TM.getTargetTriple().isAArch64();
  isThumb = Asm->TM.getTargetTriple().isThumb();
}

WinException::~WinException() = default;

/// endModule - Emit all exception information that should come after the
/// content.
void WinException::endModule() {
  auto &OS = *Asm->OutStreamer;
  const Module *M = MMI->getModule();
  for (const Function &F : *M)
    if (F.hasFnAttribute("safeseh"))
      OS.emitCOFFSafeSEH(Asm->getSymbol(&F));

  if (M->getModuleFlag("ehcontguard") && !EHContTargets.empty()) {
    // Emit the symbol index of each ehcont target.
    OS.switchSection(Asm->OutContext.getObjectFileInfo()->getGEHContSection());
    for (const MCSymbol *S : EHContTargets) {
      OS.emitCOFFSymbolIndex(S);
    }
  }
}

void WinException::beginFunction(const MachineFunction *MF) {
  shouldEmitMoves = shouldEmitPersonality = shouldEmitLSDA = false;

  // If any landing pads survive, we need an EH table.
  bool hasLandingPads = !MF->getLandingPads().empty();
  bool hasEHFunclets = MF->hasEHFunclets();

  const Function &F = MF->getFunction();

  X86FuncletNumbers.clear();

  shouldEmitMoves = Asm->needsSEHMoves() && MF->hasWinCFI();

  const TargetLoweringObjectFile &TLOF = Asm->getObjFileLowering();
  unsigned PerEncoding = TLOF.getPersonalityEncoding();

  EHPersonality Per = EHPersonality::Unknown;
  const Function *PerFn = nullptr;
  if (F.hasPersonalityFn()) {
    PerFn = dyn_cast<Function>(F.getPersonalityFn()->stripPointerCasts());
    Per = classifyEHPersonality(PerFn);
  }

  // Calls in a nounwind function can themselves acquire nounwind during IR
  // optimization even though FH4 is what enforces that contract. Test for a
  // surviving non-intrinsic call rather than Instruction::mayThrow(). A
  // direct call to a function that is itself nounwind (extern "C" under /EHsc,
  // noexcept) cannot throw into this frame; cl /O2 drops the record when only
  // such calls remain, cl /Od keeps it for any call.
  bool CountNounwindCallees = F.hasOptNone();
  bool IsFH4Noexcept =
      F.hasPersonalityFn() && F.hasFnAttribute(MSVCXXEH4NoexceptAttr) &&
      isMSVCXXEH4Personality(F.getPersonalityFn()) &&
      llvm::any_of(F, [&](const BasicBlock &BB) {
        return llvm::any_of(BB, [&](const Instruction &I) {
          const auto *CB = dyn_cast<CallBase>(&I);
          const Function *Callee = CB ? CB->getCalledFunction() : nullptr;
          return CB && (!Callee ||
                        (!Callee->isIntrinsic() &&
                         (CountNounwindCallees || !Callee->doesNotThrow())));
        });
      });
  bool forceEmitPersonality = F.hasPersonalityFn() &&
                              F.needsUnwindTableEntry() &&
                              (!isNoOpWithoutInvoke(Per) || IsFH4Noexcept);

  // A personality that is not a function, such as a null pointer, leaves PerFn
  // empty. Nothing downstream can emit a symbol for it, so gate both cases on
  // it, the same way DwarfCFIException does.
  shouldEmitPersonality =
      (forceEmitPersonality || ((hasLandingPads || hasEHFunclets) &&
                                PerEncoding != dwarf::DW_EH_PE_omit)) &&
      PerFn;

  unsigned LSDAEncoding = TLOF.getLSDAEncoding();
  shouldEmitLSDA = shouldEmitPersonality &&
    LSDAEncoding != dwarf::DW_EH_PE_omit;

  // If we're not using CFI, we don't want the CFI or the personality, but we
  // might want EH tables if we had EH pads.
  if (!Asm->MAI.usesWindowsCFI()) {
    if (Per == EHPersonality::MSVC_X86SEH && !hasEHFunclets) {
      // If this is 32-bit SEH and we don't have any funclets (really invokes),
      // make sure we emit the parent offset label. Some unreferenced filter
      // functions may still refer to it.
      const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();
      StringRef FLinkageName =
          GlobalValue::dropLLVMManglingEscape(MF->getFunction().getName());
      emitEHRegistrationOffsetLabel(FuncInfo, FLinkageName);
    }
    if (Per == EHPersonality::MSVC_CXX && hasEHFunclets &&
        Asm->TM.getTargetTriple().getArch() == Triple::x86)
      numberX86Funclets(*MF->getWinEHFuncInfo());
    shouldEmitLSDA = hasEHFunclets;
    shouldEmitPersonality = false;
    return;
  }

  // openrt F100: x64 only (the nop that keeps a return address off a label is
  // emitted by the X86 printer).
  if (Per == EHPersonality::MSVC_CXX && shouldEmitPersonality &&
      Asm->TM.getTargetTriple().getArch() == Triple::x86_64)
    planNoUnwindCallLabels(Asm, isMSVCXXEH4Personality(F.getPersonalityFn()));

  beginFunclet(MF->front(), Asm->CurrentFnSym);
}

void WinException::markFunctionEnd() {
  if (isAArch64 && CurrentFuncletEntry &&
      (shouldEmitMoves || shouldEmitPersonality))
    Asm->OutStreamer->emitWinCFIFuncletOrFuncEnd();
}

/// endFunction - Gather and emit post-function exception information.
///
void WinException::endFunction(const MachineFunction *MF) {
  if (!shouldEmitPersonality && !shouldEmitMoves && !shouldEmitLSDA)
    return;

  const Function &F = MF->getFunction();
  EHPersonality Per = EHPersonality::Unknown;
  if (F.hasPersonalityFn())
    Per = classifyEHPersonality(F.getPersonalityFn()->stripPointerCasts());

  endFuncletImpl();

  if (!MF->getEHContTargets().empty()) {
    // Copy the function's EH Continuation targets to a module-level list.
    llvm::append_range(EHContTargets, MF->getEHContTargets());
  }

  // endFunclet will emit the necessary .xdata tables for table-based SEH.
  if (Per == EHPersonality::MSVC_TableSEH && MF->hasEHFunclets())
    return;

  if (shouldEmitPersonality || shouldEmitLSDA) {
    Asm->OutStreamer->pushSection();

    // Just switch sections to the right xdata section.
    MCSection *XData = Asm->OutStreamer->getAssociatedXDataSection(
        Asm->OutStreamer->getCurrentSectionOnly());
    Asm->OutStreamer->switchSection(XData);

    // Emit the tables appropriate to the personality function in use. If we
    // don't recognize the personality, assume it uses an Itanium-style LSDA.
    if (Per == EHPersonality::MSVC_TableSEH)
      emitCSpecificHandlerTable(MF);
    else if (Per == EHPersonality::MSVC_X86SEH)
      emitExceptHandlerTable(MF);
    else if (Per == EHPersonality::MSVC_CXX) {
      if (isMSVCXXEH4Personality(F.getPersonalityFn()))
        emitCXXFrameHandler4Table(MF);
      else
        emitCXXFrameHandler3Table(MF);
    } else if (Per == EHPersonality::CoreCLR)
      emitCLRExceptionTable(MF);
    else
      emitExceptionTable();

    Asm->OutStreamer->popSection();
  }
}

/// Retrieve the MCSymbol for a GlobalValue or MachineBasicBlock.
static MCSymbol *getMCSymbolForMBB(AsmPrinter *Asm,
                                   const MachineBasicBlock *MBB) {
  if (!MBB)
    return nullptr;

  assert(MBB->isEHFuncletEntry());

  // Give catches and cleanups a name based off of their parent function and
  // their funclet entry block's number.
  const MachineFunction *MF = MBB->getParent();
  const Function &F = MF->getFunction();
  StringRef FuncLinkageName = GlobalValue::dropLLVMManglingEscape(F.getName());
  MCContext &Ctx = MF->getContext();
  StringRef HandlerPrefix = MBB->isCleanupFuncletEntry() ? "dtor" : "catch";
  return Ctx.getOrCreateSymbol("?" + HandlerPrefix + "$" +
                               Twine(MBB->getNumber()) + "@?0?" +
                               FuncLinkageName + "@4HA");
}

/// Number the funclets of a 32-bit x86 C++ function as MSVC does: each try
/// block, in source order, first what its body contains, then each handler
/// followed by what that contains, then one number for the end of the try
/// block; after all try blocks the unwind funclets in the order of their
/// states.
void WinException::numberX86Funclets(const WinEHFuncInfo &FuncInfo) {
  ArrayRef<WinEHTryBlockMapEntry> Tries = FuncInfo.TryBlockMap;
  auto HandlerBlock = [](const WinEHHandlerType &HT) {
    const auto *MBB = dyn_cast_if_present<MachineBasicBlock *>(HT.Handler);
    return MBB ? MBB->getBasicBlock() : nullptr;
  };
  // The index of the handler of A that contains B.
  auto ContainingHandler = [&](const WinEHTryBlockMapEntry &A,
                               const WinEHTryBlockMapEntry &B) -> int {
    const BasicBlock *BB =
        B.HandlerArray.empty() ? nullptr : HandlerBlock(B.HandlerArray.front());
    const Value *Pad = BB ? &*BB->getFirstNonPHIIt() : nullptr;
    while (const auto *FPI = dyn_cast_or_null<FuncletPadInst>(Pad)) {
      for (auto [I, HT] : enumerate(A.HandlerArray))
        if (HandlerBlock(HT) == FPI->getParent())
          return I;
      const auto *CPI = dyn_cast<CatchPadInst>(FPI);
      Pad = CPI ? CPI->getCatchSwitch()->getParentPad() : FPI->getParentPad();
    }
    return 0;
  };

  // The try blocks directly inside the body (-1) or a handler of another one;
  // those of the function itself are under {-1, -1}.
  DenseMap<std::pair<int, int>, SmallVector<int, 2>> Children;
  for (auto [BI, B] : enumerate(Tries)) {
    std::pair<int, int> Parent(-1, -1);
    int ParentSpan = INT_MAX;
    for (auto [AI, A] : enumerate(Tries)) {
      int Span = A.CatchHigh - A.TryLow;
      if (AI == BI || Span >= ParentSpan)
        continue;
      if (A.TryLow <= B.TryLow && B.CatchHigh <= A.TryHigh)
        Parent = {int(AI), -1};
      else if (A.TryHigh < B.TryLow && B.CatchHigh <= A.CatchHigh)
        Parent = {int(AI), ContainingHandler(A, B)};
      else
        continue;
      ParentSpan = Span;
    }
    Children[Parent].push_back(BI);
  }

  unsigned Number = 0;
  auto Visit = [&](auto &Self, std::pair<int, int> Parent) -> void {
    auto It = Children.find(Parent);
    if (It == Children.end())
      return;
    SmallVector<int, 2> Inner = It->second;
    llvm::stable_sort(
        Inner, [&](int L, int R) { return Tries[L].TryLow < Tries[R].TryLow; });
    for (int T : Inner) {
      Self(Self, {T, -1});
      for (auto [I, HT] : enumerate(Tries[T].HandlerArray)) {
        if (const auto *MBB =
                dyn_cast_if_present<MachineBasicBlock *>(HT.Handler))
          X86FuncletNumbers.try_emplace(MBB, Number);
        ++Number;
        Self(Self, {T, int(I)});
      }
      ++Number;
    }
  };
  Visit(Visit, {-1, -1});
  for (const CxxUnwindMapEntry &UME : FuncInfo.CxxUnwindMap)
    if (const auto *MBB = dyn_cast_if_present<MachineBasicBlock *>(UME.Cleanup))
      if (X86FuncletNumbers.try_emplace(MBB, Number).second)
        ++Number;
}

MCSymbol *WinException::getFuncletSymbol(const MachineBasicBlock *MBB) {
  auto It = X86FuncletNumbers.find(MBB);
  if (It == X86FuncletNumbers.end())
    return getMCSymbolForMBB(Asm, MBB);
  StringRef Prefix =
      MBB->isCleanupFuncletEntry() ? "__unwindfunclet$" : "__catch$";
  const Function &F = MBB->getParent()->getFunction();
  return Asm->OutContext.getOrCreateSymbol(
      Prefix + Asm->getSymbol(&F)->getName() + "$" + Twine(It->second));
}

static bool isOwnedBy(const MBBOrBasicBlock &Owner,
                      const MachineBasicBlock *Funclet) {
  if (!Funclet || !Funclet->isEHFuncletEntry())
    return !Owner;
  return Owner && cast<MachineBasicBlock *>(Owner) == Funclet;
}

static bool funcletNeedsFH4Handler(const MachineBasicBlock &MBB,
                                   const WinEHFuncInfo &FuncInfo) {
  if (!MBB.isEHFuncletEntry())
    return true;
  if (MBB.isCleanupFuncletEntry())
    return false;
  if (MBB.getParent()->getFunction().hasFnAttribute(MSVCXXEH4NoexceptAttr))
    return true;
  for (const CxxUnwindMapEntry &UME : FuncInfo.CxxUnwindMap)
    if (isOwnedBy(UME.Owner, &MBB))
      return true;
  for (const CxxUnwindMapEntry4Override &Override :
       FuncInfo.CxxUnwindMap4Overrides)
    if (isOwnedBy(Override.Entry.Owner, &MBB))
      return true;
  for (const WinEHTryBlockMapEntry &TBME : FuncInfo.TryBlockMap)
    if (isOwnedBy(TBME.Owner, &MBB))
      return true;
  return false;
}

static bool funcletNeedsFH4ExceptionHandler(const MachineBasicBlock &MBB,
                                            const WinEHFuncInfo &FuncInfo) {
  // A catch record participates in handler search even when it only owns
  // unwind actions. In particular, FrameHandler4 uses the catch-record bit to
  // recover the parent state when another exception escapes the catch.
  if (MBB.isEHFuncletEntry())
    return true;
  if (MBB.getParent()->getFunction().hasFnAttribute(MSVCXXEH4NoexceptAttr))
    return true;
  for (const WinEHTryBlockMapEntry &TBME : FuncInfo.TryBlockMap)
    if (isOwnedBy(TBME.Owner, &MBB))
      return true;
  return false;
}

static CxxUnwindMapEntry getFH4UnwindEntry(const WinEHFuncInfo &FuncInfo,
                                           const MachineBasicBlock *Funclet,
                                           int State) {
  for (const CxxUnwindMapEntry4Override &Override :
       llvm::reverse(FuncInfo.CxxUnwindMap4Overrides))
    if (Override.State == State && isOwnedBy(Override.Entry.Owner, Funclet))
      return Override.Entry;

  const CxxUnwindMapEntry &Entry = FuncInfo.CxxUnwindMap[State];
  if (isOwnedBy(Entry.Owner, Funclet))
    return Entry;

  CxxUnwindMapEntry Hole{};
  Hole.ToState = State == 0 ? -1 : 0;
  return Hole;
}

static MCSymbol *getFH4FuncInfoSymbol(AsmPrinter *Asm,
                                      const MachineFunction &MF,
                                      const MachineBasicBlock *Funclet) {
  StringRef Name =
      GlobalValue::dropLLVMManglingEscape(MF.getFunction().getName());
  if (!Funclet || !Funclet->isEHFuncletEntry())
    return Asm->OutContext.getOrCreateSymbol(Twine("$cppxdata$", Name));
  return Asm->OutContext.getOrCreateSymbol(
      Twine("$cppxdata$catch$") + Twine(Funclet->getNumber()) + "$" + Name);
}

void WinException::beginFunclet(const MachineBasicBlock &MBB,
                                MCSymbol *Sym) {
  CurrentFuncletEntry = &MBB;
  CurrentFuncletHasHandler = false;

  const Function &F = Asm->MF->getFunction();
  // If a symbol was not provided for the funclet, invent one.
  if (!Sym) {
    Sym = getFuncletSymbol(&MBB);

    // Describe our funclet symbol as a function with internal linkage.
    Asm->OutStreamer->beginCOFFSymbolDef(Sym);
    Asm->OutStreamer->emitCOFFSymbolStorageClass(COFF::IMAGE_SYM_CLASS_STATIC);
    Asm->OutStreamer->emitCOFFSymbolType(COFF::IMAGE_SYM_DTYPE_FUNCTION
                                         << COFF::SCT_COMPLEX_TYPE_SHIFT);
    Asm->OutStreamer->endCOFFSymbolDef();

    // We want our funclet's entry point to be aligned such that no nops will be
    // present after the label.
    Asm->emitAlignment(
        std::max(Asm->MF->getPreferredAlignment(), MBB.getAlignment()), &F);

    // Now that we've emitted the alignment directive, point at our funclet.
    Asm->OutStreamer->emitLabel(Sym);
  }

  // Mark 'Sym' as starting our funclet.
  if (shouldEmitMoves || shouldEmitPersonality) {
    CurrentFuncletTextSection = Asm->OutStreamer->getCurrentSectionOnly();
    Asm->OutStreamer->emitWinCFIStartProc(Sym);
  }

  if (shouldEmitPersonality) {
    const TargetLoweringObjectFile &TLOF = Asm->getObjFileLowering();
    const Function *PerFn = nullptr;

    // Determine which personality routine we are using for this funclet.
    if (F.hasPersonalityFn())
      PerFn = dyn_cast<Function>(F.getPersonalityFn()->stripPointerCasts());
    const MCSymbol *PersHandlerSym =
        TLOF.getCFIPersonalitySymbol(PerFn, Asm->TM, MMI);

    // Do not emit a .seh_handler directives for cleanup funclets.
    // FIXME: This means cleanup funclets cannot handle exceptions. Given that
    // Clang doesn't produce EH constructs inside cleanup funclets and LLVM's
    // inliner doesn't allow inlining them, this isn't a major problem in
    // practice.
    bool EmitHandler = !CurrentFuncletEntry->isCleanupFuncletEntry();
    bool IsFH4 = isMSVCXXEH4Personality(F.getPersonalityFn());
    bool Except = true;
    if (EmitHandler && IsFH4) {
      const WinEHFuncInfo &FuncInfo = *Asm->MF->getWinEHFuncInfo();
      EmitHandler = funcletNeedsFH4Handler(MBB, FuncInfo);
      if (EmitHandler)
        Except = funcletNeedsFH4ExceptionHandler(MBB, FuncInfo);
    }
    if (EmitHandler) {
      Asm->OutStreamer->emitWinEHHandler(PersHandlerSym, true, Except);
      CurrentFuncletHasHandler = true;
    }
  }
}

void WinException::endFunclet() {
  if (isAArch64 && CurrentFuncletEntry &&
      (shouldEmitMoves || shouldEmitPersonality)) {
    Asm->OutStreamer->switchSection(CurrentFuncletTextSection);
    Asm->OutStreamer->emitWinCFIFuncletOrFuncEnd();
  }
  endFuncletImpl();
}

void WinException::endFuncletImpl() {
  // No funclet to process?  Great, we have nothing to do.
  if (!CurrentFuncletEntry)
    return;

  const MachineFunction *MF = Asm->MF;
  if (shouldEmitMoves || shouldEmitPersonality) {
    const Function &F = MF->getFunction();
    EHPersonality Per = EHPersonality::Unknown;
    if (F.hasPersonalityFn())
      Per = classifyEHPersonality(F.getPersonalityFn()->stripPointerCasts());

    bool IsFH4 =
        F.hasPersonalityFn() && isMSVCXXEH4Personality(F.getPersonalityFn());
    if (Per == EHPersonality::MSVC_CXX && IsFH4) {
      if (CurrentFuncletHasHandler) {
        Asm->OutStreamer->emitWinEHHandlerData();
        MCSymbol *FuncInfoXData =
            getFH4FuncInfoSymbol(Asm, *MF, CurrentFuncletEntry);
        Asm->OutStreamer->emitValue(create32bitRef(FuncInfoXData), 4);
      }
    } else if (Per == EHPersonality::MSVC_CXX && shouldEmitPersonality &&
               !CurrentFuncletEntry->isCleanupFuncletEntry()) {
      // Emit an UNWIND_INFO struct describing the prologue.
      Asm->OutStreamer->emitWinEHHandlerData();

      // If this is a C++ catch funclet (or the parent function),
      // emit a reference to the LSDA for the parent function.
      StringRef FuncLinkageName = GlobalValue::dropLLVMManglingEscape(F.getName());
      MCSymbol *FuncInfoXData = Asm->OutContext.getOrCreateSymbol(
          Twine("$cppxdata$", FuncLinkageName));
      Asm->OutStreamer->emitValue(create32bitRef(FuncInfoXData), 4);
    } else if (Per == EHPersonality::MSVC_TableSEH && MF->hasEHFunclets() &&
               !CurrentFuncletEntry->isEHFuncletEntry()) {
      // Emit an UNWIND_INFO struct describing the prologue.
      Asm->OutStreamer->emitWinEHHandlerData();

      // If this is the parent function in Win64 SEH, emit the LSDA immediately
      // following .seh_handlerdata.
      emitCSpecificHandlerTable(MF);
    } else if (shouldEmitPersonality || shouldEmitLSDA) {
      // Emit an UNWIND_INFO struct describing the prologue.
      Asm->OutStreamer->emitWinEHHandlerData();
      // In these cases, no further info is written to the .xdata section
      // right here, but is written by e.g. emitExceptionTable in endFunction()
      // above.
    } else {
      // No need to emit the EH handler data right here if nothing needs
      // writing to the .xdata section; it will be emitted for all
      // functions that need it in the end anyway.
    }

    // Switch back to the funclet start .text section now that we are done
    // writing to .xdata, and emit an .seh_endproc directive to mark the end of
    // the function.
    Asm->OutStreamer->switchSection(CurrentFuncletTextSection);
    Asm->OutStreamer->emitWinCFIEndProc();
  }

  // Let's make sure we don't try to end the same funclet twice.
  CurrentFuncletEntry = nullptr;
  CurrentFuncletHasHandler = false;
}

const MCExpr *WinException::create32bitRef(const MCSymbol *Value) {
  if (!Value)
    return MCConstantExpr::create(0, Asm->OutContext);
  auto Spec = useImageRel32 ? uint16_t(MCSymbolRefExpr::VK_COFF_IMGREL32) : 0;
  return MCSymbolRefExpr::create(Value, Spec, Asm->OutContext);
}

const MCExpr *WinException::create32bitRef(const GlobalValue *GV) {
  if (!GV)
    return MCConstantExpr::create(0, Asm->OutContext);
  return create32bitRef(Asm->getSymbol(GV));
}

const MCExpr *WinException::getLabel(const MCSymbol *Label) {
  return MCSymbolRefExpr::create(Label, MCSymbolRefExpr::VK_COFF_IMGREL32,
                                 Asm->OutContext);
}

const MCExpr *WinException::getOffset(const MCSymbol *OffsetOf,
                                      const MCSymbol *OffsetFrom) {
  return MCBinaryExpr::createSub(
      MCSymbolRefExpr::create(OffsetOf, Asm->OutContext),
      MCSymbolRefExpr::create(OffsetFrom, Asm->OutContext), Asm->OutContext);
}

const MCExpr *WinException::getOffsetPlusOne(const MCSymbol *OffsetOf,
                                             const MCSymbol *OffsetFrom) {
  return MCBinaryExpr::createAdd(getOffset(OffsetOf, OffsetFrom),
                                 MCConstantExpr::create(1, Asm->OutContext),
                                 Asm->OutContext);
}

int WinException::getFrameIndexOffset(int FrameIndex,
                                      const WinEHFuncInfo &FuncInfo) {
  const TargetFrameLowering &TFI = *Asm->MF->getSubtarget().getFrameLowering();
  Register UnusedReg;
  if (Asm->MAI.usesWindowsCFI()) {
    StackOffset Offset =
        TFI.getFrameIndexReferencePreferSP(*Asm->MF, FrameIndex, UnusedReg,
                                           /*IgnoreSPUpdates*/ true);
    assert(UnusedReg ==
           Asm->MF->getSubtarget()
               .getTargetLowering()
               ->getStackPointerRegisterToSaveRestore());
    return Offset.getFixed();
  }

  // For 32-bit, offsets should be relative to the end of the EH registration
  // node. For 64-bit, it's relative to SP at the end of the prologue.
  assert(FuncInfo.EHRegNodeEndOffset != INT_MAX);
  StackOffset Offset = TFI.getFrameIndexReference(*Asm->MF, FrameIndex, UnusedReg);
  Offset += StackOffset::getFixed(FuncInfo.EHRegNodeEndOffset);
  assert(!Offset.getScalable() &&
         "Frame offsets with a scalable component are not supported");
  return Offset.getFixed();
}

namespace {

/// Top-level state used to represent unwind to caller
const int NullState = -1;

struct InvokeStateChange {
  /// EH Label immediately after the last invoke in the previous state, or
  /// nullptr if the previous state was the null state.
  const MCSymbol *PreviousEndLabel;

  /// EH label immediately before the first invoke in the new state, or nullptr
  /// if the new state is the null state.
  const MCSymbol *NewStartLabel;

  /// State of the invoke following NewStartLabel, or NullState to indicate
  /// the presence of calls which may unwind to caller.
  int NewState;

  /// The change to the null state is made for a nounwind call that the control
  /// flow does not reach in the current state (see BlockEntryStates).
  bool AtNoUnwindCall = false;
};

/// openrt F82: EH state at the entry of each block along the control flow.
/// The invoke state iterator walks blocks in layout order and a nounwind call
/// changes nothing there, so such a call took the state of whatever invoke was
/// laid out before it, even one it is never reached from: after inlining, a
/// call reached only from the entry ran under an unrelated inlined try, and
/// __CxxFrameHandler4 resumed that try's catch in the wrong code. cl keeps the
/// call in the state of its region (terminate when the region has no try).
/// This map gives the state that reaches each block: the meet over its
/// predecessors, where two states meet in their nearest common ancestor on the
/// unwind chain (or, F99, in a deeper state whose scope end is still ahead)
/// and a catchret edge brings the state around the try.
/// UnknownFlowState stands for the base state of the range being walked.
struct BlockEntryStates {
  DenseMap<const MachineBasicBlock *, int> In;
  /// openrt F89: callees that are nounwind at every plain call in this
  /// function although their declaration is not. clang marks only the call
  /// for an extern "C" function under /EHsc at /Od (CL-EXTERNC-OD: the
  /// declaration stays may-throw so the call can still reach a catch through
  /// an invoke; without an enclosing catch it is a nounwind call). Taking such
  /// a call as may-throw reset the state to -1 before it, and a throw from it
  /// skipped the cleanups of the enclosing scope; cl keeps the call in that
  /// scope's state (`D d(1); g(0); cf(1);`: cl runs ~D, x64 and x86, /Od and
  /// /O2).
  SmallPtrSet<const Function *, 8> NoUnwindCallees;
  int lookup(const MachineBasicBlock *MBB) const { return In.lookup(MBB); }
};
const int UnknownFlowState = INT_MIN;

/// The callee of a call MI: its only Function operand (the rule of
/// EHStreamer::callToNoUnwindFunction), or null.
static const Function *getSingleCallee(const MachineInstr &MI) {
  const Function *Callee = nullptr;
  for (const MachineOperand &MO : MI.operands()) {
    if (!MO.isGlobal())
      continue;
    const auto *F = dyn_cast<Function>(MO.getGlobal());
    if (!F)
      continue;
    if (Callee)
      return nullptr;
    Callee = F;
  }
  return Callee;
}

/// A call that cannot unwind: its callee is nounwind, or (C++ EH tables) every
/// plain call of the callee in this function is marked nounwind.
static bool isNoUnwindCall(const MachineInstr &MI,
                           const BlockEntryStates *ES) {
  if (EHStreamer::callToNoUnwindFunction(&MI))
    return true;
  if (!ES || ES->NoUnwindCallees.empty())
    return false;
  const Function *Callee = getSingleCallee(MI);
  return Callee && ES->NoUnwindCallees.count(Callee);
}

/// openrt F89: a nounwind call of the destructor the cleanup of flow state \p S
/// runs ends that object's scope on the normal path; the flow state after it
/// is the next one out (getWinCXXCleanupCallee). Without it a nounwind call
/// after `{ D d(1); g(0); }` stayed in d's state, and a throw from it destroyed
/// d again (cl: state -1 after the scope).
static int popAtCleanupCall(const WinEHFuncInfo &EHInfo, int S,
                            const MachineInstr &MI) {
  if (S < 0)
    return S;
  const Function *Callee = getSingleCallee(MI);
  if (Callee && Callee == getWinCXXCleanupCallee(EHInfo, S))
    return EHInfo.CxxUnwindMap[S].ToState;
  return S;
}

static void computeNoUnwindCallees(const Function &Fn,
                                   SmallPtrSetImpl<const Function *> &Out) {
  if (!Fn.hasPersonalityFn() ||
      classifyEHPersonality(Fn.getPersonalityFn()) != EHPersonality::MSVC_CXX)
    return;
  // Invokes are lowered between EH labels and never asked; a plain call of the
  // callee without the attribute (e.g. in a cleanup) keeps it may-throw.
  DenseMap<const Function *, bool> AllNoUnwind;
  for (const BasicBlock &BB : Fn)
    for (const Instruction &I : BB) {
      const auto *CI = dyn_cast<CallInst>(&I);
      if (!CI)
        continue;
      const Function *Callee = CI->getCalledFunction();
      if (!Callee || Callee->isIntrinsic() || Callee->doesNotThrow())
        continue;
      auto Ins = AllNoUnwind.try_emplace(Callee, true);
      Ins.first->second &= CI->doesNotThrow();
    }
  for (const auto &KV : AllNoUnwind)
    if (KV.second)
      Out.insert(KV.first);
}

static int meetFlowStates(const WinEHFuncInfo &EHInfo, int A, int B) {
  if (A == B || A == UnknownFlowState || B == UnknownFlowState)
    return A == B ? A : UnknownFlowState;
  auto Depth = [&](int S) {
    int D = 0;
    for (; S != NullState; S = EHInfo.CxxUnwindMap[S].ToState)
      ++D;
    return D;
  };
  int DA = Depth(A), DB = Depth(B);
  for (; DA > DB; --DA)
    A = EHInfo.CxxUnwindMap[A].ToState;
  for (; DB > DA; --DB)
    B = EHInfo.CxxUnwindMap[B].ToState;
  while (A != B) {
    A = EHInfo.CxxUnwindMap[A].ToState;
    B = EHInfo.CxxUnwindMap[B].ToState;
  }
  return A;
}

/// openrt F99: is the end of the scope whose cleanup calls \p Callee still
/// ahead of the entry of each block? True when every path from there to a
/// return runs a nounwind call of \p Callee (the destructor call that ends the
/// scope on the normal path) before any call that may throw: such a call is
/// not an invoke, so it is outside every scope. A path that never returns does
/// not count against it. Greatest fixed point, so a loop inside the scope
/// keeps it.
static void computeScopeEndPending(const MachineFunction &MF,
                                   const WinEHFuncInfo &EHInfo,
                                   const BlockEntryStates &ES,
                                   const Function *Callee,
                                   DenseMap<const MachineBasicBlock *, bool> &P) {
  enum { Through, Ends, Leaves };
  DenseMap<const MachineBasicBlock *, int> Kind;
  for (const MachineBasicBlock &MBB : MF) {
    int K = Through;
    const MCSymbol *InvokeEnd = nullptr;
    for (const MachineInstr &MI : MBB) {
      if (MI.isEHLabel()) {
        MCSymbol *Label = MI.getOperand(0).getMCSymbol();
        if (Label == InvokeEnd) {
          InvokeEnd = nullptr;
          continue;
        }
        auto It = EHInfo.LabelToStateMap.find(Label);
        if (It != EHInfo.LabelToStateMap.end())
          InvokeEnd = It->second.second;
        continue;
      }
      if (InvokeEnd || !MI.isCall())
        continue;
      if (!isNoUnwindCall(MI, &ES)) {
        K = Leaves;
        break;
      }
      if (getSingleCallee(MI) == Callee) {
        K = Ends;
        break;
      }
    }
    if (K == Through && MBB.succ_empty() && MBB.isReturnBlock())
      K = Leaves;
    Kind[&MBB] = K;
    P[&MBB] = K != Leaves;
  }
  for (bool Changed = true; Changed;) {
    Changed = false;
    for (const MachineBasicBlock &MBB : MF) {
      if (Kind[&MBB] != Through || !P[&MBB])
        continue;
      for (const MachineBasicBlock *Succ : MBB.successors()) {
        if (Succ->isEHPad() || Succ->isEHFuncletEntry() || P[Succ])
          continue;
        P[&MBB] = false;
        Changed = true;
        break;
      }
    }
  }
}

static void computeBlockEntryStates(const MachineFunction &MF,
                                    const WinEHFuncInfo &EHInfo,
                                    BlockEntryStates &ES) {
  computeNoUnwindCallees(MF.getFunction(), ES.NoUnwindCallees);
  auto &In = ES.In;
  const int Top = INT_MAX;
  DenseMap<const MachineBasicBlock *, const MachineBasicBlock *> Funclet;
  const MachineBasicBlock *CurFunclet = &MF.front();
  for (const MachineBasicBlock &MBB : MF) {
    if (MBB.isEHFuncletEntry())
      CurFunclet = &MBB;
    Funclet[&MBB] = CurFunclet;
  }
  auto IsFixed = [&](const MachineBasicBlock &MBB) {
    return &MBB == &MF.front() || MBB.isEHPad() || MBB.isEHFuncletEntry();
  };
  // State a catchret from a catch funclet returns to: the one around the try.
  auto CatchRetState = [&](const MachineBasicBlock *Entry) {
    const BasicBlock *BB = Entry->getBasicBlock();
    if (!BB)
      return UnknownFlowState;
    auto *CatchPad = dyn_cast<CatchPadInst>(BB->getFirstNonPHIIt());
    if (!CatchPad)
      return UnknownFlowState;
    auto It = EHInfo.FuncletBaseStateMap.find(CatchPad);
    if (It == EHInfo.FuncletBaseStateMap.end())
      return UnknownFlowState;
    return EHInfo.CxxUnwindMap[It->second].ToState;
  };
  auto Transfer = [&](const MachineBasicBlock &MBB, int S) {
    const MCSymbol *InvokeEnd = nullptr;
    for (const MachineInstr &MI : MBB) {
      if (MI.isEHLabel()) {
        MCSymbol *Label = MI.getOperand(0).getMCSymbol();
        if (Label == InvokeEnd) {
          InvokeEnd = nullptr;
          continue;
        }
        auto It = EHInfo.LabelToStateMap.find(Label);
        if (It != EHInfo.LabelToStateMap.end()) {
          S = It->second.first;
          InvokeEnd = It->second.second;
        }
        continue;
      }
      if (!InvokeEnd && MI.isCall())
        S = isNoUnwindCall(MI, &ES) ? popAtCleanupCall(EHInfo, S, MI)
                                    : UnknownFlowState;
    }
    return S;
  };
  // openrt F99: at a merge the nearest common ancestor is the outer state
  // when one path skips the calls of a scope: `X d(1); if (k) g(0); cf(1);`
  // reached cf in d's state after g and in the base state around it, met in
  // the base state, and a throw from cf skipped ~X. cl keeps d's state for
  // the whole scope of d. The merge now keeps the deepest state one of the
  // paths brings whose scope end is still ahead on every path (the nounwind
  // destructor call the cleanup of that state also makes,
  // computeScopeEndPending); the scope of a state is lexical, so a point from
  // which it must still be ended is inside it. Without such a call (inlined
  // destructor) the merge stays the common ancestor.
  DenseMap<const Function *, DenseMap<const MachineBasicBlock *, bool>>
      Pending;
  auto ScopeEndPending = [&](int S, const MachineBasicBlock &MBB) {
    const Function *Callee = getWinCXXCleanupCallee(EHInfo, S);
    if (!Callee)
      return false;
    auto Ins = Pending.try_emplace(Callee);
    if (Ins.second)
      computeScopeEndPending(MF, EHInfo, ES, Callee, Ins.first->second);
    return Ins.first->second.lookup(&MBB);
  };
  // A catch handler's states end at its base state: outside the funclet.
  SmallDenseSet<int, 8> CatchBaseStates;
  for (const auto &KV : EHInfo.FuncletBaseStateMap)
    CatchBaseStates.insert(KV.second);
  auto IsAncestorOrSelf = [&](int A, int S) {
    for (; S != NullState; S = EHInfo.CxxUnwindMap[S].ToState)
      if (S == A)
        return true;
    return false;
  };
  auto Raise = [&](const MachineBasicBlock &MBB, int Meet,
                   ArrayRef<int> Vals) {
    int Best = Meet;
    for (int V : Vals) {
      if (V < 0 || V == Meet)
        continue;
      int Cand = UnknownFlowState;
      for (int S = V; S != NullState && S != Meet;
           S = EHInfo.CxxUnwindMap[S].ToState) {
        if (CatchBaseStates.count(S))
          break;
        if (ScopeEndPending(S, MBB)) {
          Cand = S;
          break;
        }
      }
      if (Cand == UnknownFlowState)
        continue;
      if (Best == Meet || IsAncestorOrSelf(Best, Cand))
        Best = Cand;
      else if (!IsAncestorOrSelf(Cand, Best))
        return Meet; // two unrelated scopes: no evidence for either
    }
    return Best;
  };
  // Each round recomputes a block from its predecessors (no value of an
  // earlier round is kept: a raised state must come from a path that still
  // brings it). The plain meet only descends and reaches its fixed point; the
  // raising one is cut off after MaxRaiseRounds and redone without raising.
  const unsigned MaxRaiseRounds = 64;
  auto Solve = [&](bool WithRaise) {
    DenseMap<const MachineBasicBlock *, int> Out;
    for (const MachineBasicBlock &MBB : MF) {
      In[&MBB] = IsFixed(MBB) ? UnknownFlowState : Top;
      Out[&MBB] = Top;
    }
    SmallVector<int, 8> Vals;
    unsigned Rounds = 0;
    for (bool Changed = true; Changed;) {
      if (WithRaise && ++Rounds > MaxRaiseRounds)
        return false;
      Changed = false;
      for (const MachineBasicBlock &MBB : MF) {
        int NewIn = UnknownFlowState;
        if (!IsFixed(MBB)) {
          Vals.clear();
          for (const MachineBasicBlock *Pred : MBB.predecessors()) {
            int PredOut = Out.lookup(Pred);
            if (PredOut == Top)
              continue;
            Vals.push_back(Funclet[Pred] == Funclet[&MBB]
                               ? PredOut
                               : CatchRetState(Funclet[Pred]));
          }
          NewIn = Top;
          if (!Vals.empty()) {
            NewIn = Vals[0];
            for (int V : Vals)
              NewIn = meetFlowStates(EHInfo, NewIn, V);
            if (WithRaise)
              NewIn = Raise(MBB, NewIn, Vals);
          }
        }
        int NewOut = NewIn == Top ? Top : Transfer(MBB, NewIn);
        int &CurIn = In[&MBB];
        int &CurOut = Out[&MBB];
        if (CurIn != NewIn || CurOut != NewOut) {
          CurIn = NewIn;
          CurOut = NewOut;
          Changed = true;
        }
      }
    }
    return true;
  };
  // /EHa: the scope intrinsics mark the scopes, nothing to infer.
  if (isAsynchEHFunction(MF.getFunction()) || !Solve(true))
    Solve(false);
  for (auto &KV : In)
    if (KV.second == Top)
      KV.second = UnknownFlowState;
}

/// openrt F100: labels at nounwind calls for the x64 ip2state table
/// (WinEHFuncInfo::NoUnwindCallLabels). An entry of the table starts at a
/// label, and only invokes had labels: a state change at a nounwind call was
/// placed at the end label of the invoke laid out before it, so it also
/// covered the nounwind calls between that invoke and the call (`{ X d(1);
/// g(0); cf(1); } ch(0);`: the reset before ch covered cf, a throw from cf
/// skipped ~X; cl ends d's state after cf). Now the state of a nounwind call
/// that runs in the current state ends after that call (post-instruction
/// symbol), and a nounwind call reached in a state while the layout is in the
/// base state starts it at the call (pre-instruction symbol). In planning mode
/// (beginFunction, final layout) a missing label is created and set on the
/// instruction; the table builders only find planned labels, so a call without
/// one keeps the previous placement.
struct NoUnwindCallLabeler {
  const WinEHFuncInfo &EHInfo;
  /// Planning: the same info, writable, and the function to set symbols in.
  WinEHFuncInfo *PlanInfo = nullptr;
  MachineFunction *PlanMF = nullptr;
  MCContext *Ctx = nullptr;
  /// Plan a label for the reset at the end of a range.
  bool LabelRangeEnd = false;

  explicit NoUnwindCallLabeler(const WinEHFuncInfo &EHInfo) : EHInfo(EHInfo) {}

  MCSymbol *get(const MachineInstr *MI, bool Post,
                bool AtRangeEnd = false) const {
    auto It = EHInfo.NoUnwindCallLabels.find(MI);
    if (It != EHInfo.NoUnwindCallLabels.end())
      if (MCSymbol *S = Post ? It->second.second : It->second.first)
        return S;
    if (!PlanMF || (AtRangeEnd && !LabelRangeEnd))
      return nullptr;
    // The machine function is not const while it is printed (AsmPrinter::MF).
    auto *Call = const_cast<MachineInstr *>(MI);
    // Keep a symbol another feature has set (heap allocation site, setjmp).
    MCSymbol *S = Post ? Call->getPostInstrSymbol() : Call->getPreInstrSymbol();
    if (!S) {
      S = Ctx->createTempSymbol();
      if (Post)
        Call->setPostInstrSymbol(*PlanMF, S);
      else
        Call->setPreInstrSymbol(*PlanMF, S);
    }
    auto &Labels = PlanInfo->NoUnwindCallLabels[MI];
    (Post ? Labels.second : Labels.first) = S;
    return S;
  }
};

/// Iterator that reports all the invoke state changes in a range of machine
/// basic blocks.  Changes to the null state are reported whenever a call that
/// may unwind to caller is encountered.  The MBB range is expected to be an
/// entire function or funclet, and the start and end of the range are treated
/// as being in the NullState even if there's not an unwind-to-caller call
/// before the first invoke or after the last one (i.e., the first state change
/// reported is the first change to something other than NullState, and a
/// change back to NullState is always reported at the end of iteration).
class InvokeStateChangeIterator {
  InvokeStateChangeIterator(const WinEHFuncInfo &EHInfo,
                            MachineFunction::const_iterator MFI,
                            MachineFunction::const_iterator MFE,
                            MachineBasicBlock::const_iterator MBBI,
                            int BaseState, const BlockEntryStates *EntryStates,
                            const NoUnwindCallLabeler *Labeler)
      : EHInfo(EHInfo), MFI(MFI), MFE(MFE), MBBI(MBBI), BaseState(BaseState),
        EntryStates(EntryStates), Labeler(Labeler) {
    LastStateChange.PreviousEndLabel = nullptr;
    LastStateChange.NewStartLabel = nullptr;
    LastStateChange.NewState = BaseState;
    if (EntryStates && MFI != MFE)
      FlowState = EntryStates->lookup(&*MFI);
    scan();
  }

public:
  static iterator_range<InvokeStateChangeIterator>
  range(const WinEHFuncInfo &EHInfo, MachineFunction::const_iterator Begin,
        MachineFunction::const_iterator End, int BaseState = NullState,
        const BlockEntryStates *EntryStates = nullptr,
        const NoUnwindCallLabeler *Labeler = nullptr) {
    // Reject empty ranges to simplify bookkeeping by ensuring that we can get
    // the end of the last block.
    assert(Begin != End);
    auto BlockBegin = Begin->begin();
    auto BlockEnd = std::prev(End)->end();
    return make_range(
        InvokeStateChangeIterator(EHInfo, Begin, End, BlockBegin, BaseState,
                                  EntryStates, Labeler),
        InvokeStateChangeIterator(EHInfo, End, End, BlockEnd, BaseState,
                                  EntryStates, Labeler));
  }

  // Iterator methods.
  bool operator==(const InvokeStateChangeIterator &O) const {
    assert(BaseState == O.BaseState);
    // Must be visiting same block.
    if (MFI != O.MFI)
      return false;
    // Must be visiting same isntr.
    if (MBBI != O.MBBI)
      return false;
    // At end of block/instr iteration, we can still have two distinct states:
    // one to report the final EndLabel, and another indicating the end of the
    // state change iteration.  Check for CurrentEndLabel equality to
    // distinguish these.
    return CurrentEndLabel == O.CurrentEndLabel;
  }

  bool operator!=(const InvokeStateChangeIterator &O) const {
    return !operator==(O);
  }
  InvokeStateChange &operator*() { return LastStateChange; }
  InvokeStateChange *operator->() { return &LastStateChange; }
  InvokeStateChangeIterator &operator++() { return scan(); }

private:
  InvokeStateChangeIterator &scan();

  /// Label at which the current state ends: after the last nounwind call that
  /// ran in it (openrt F100, when that call has a label), else the end label
  /// of its last invoke.
  const MCSymbol *endLabel(bool AtRangeEnd = false) const {
    if (Labeler && CurrentEndCall)
      if (MCSymbol *S = Labeler->get(CurrentEndCall, /*Post=*/true, AtRangeEnd))
        return S;
    return CurrentEndLabel;
  }

  const WinEHFuncInfo &EHInfo;
  const MCSymbol *CurrentEndLabel = nullptr;
  MachineFunction::const_iterator MFI;
  MachineFunction::const_iterator MFE;
  MachineBasicBlock::const_iterator MBBI;
  InvokeStateChange LastStateChange;
  bool VisitingInvoke = false;
  int BaseState;
  /// Null: nounwind calls keep the current state (SEH, CLR).
  const BlockEntryStates *EntryStates;
  /// State that reaches the current instruction along the control flow.
  int FlowState = UnknownFlowState;
  /// Null: no labels at nounwind calls (SEH, CLR).
  const NoUnwindCallLabeler *Labeler;
  /// Last nounwind call that ran in the current (non-base) state after
  /// CurrentEndLabel, or null.
  const MachineInstr *CurrentEndCall = nullptr;
};

} // end anonymous namespace

InvokeStateChangeIterator &InvokeStateChangeIterator::scan() {
  bool IsNewBlock = false;
  for (; MFI != MFE; ++MFI, IsNewBlock = true) {
    if (IsNewBlock) {
      MBBI = MFI->begin();
      if (EntryStates)
        FlowState = EntryStates->lookup(&*MFI);
    }
    for (auto MBBE = MFI->end(); MBBI != MBBE; ++MBBI) {
      const MachineInstr &MI = *MBBI;
      bool MayThrow = !VisitingInvoke && MI.isCall() &&
                      !isNoUnwindCall(MI, EntryStates);
      if (MayThrow)
        FlowState = UnknownFlowState;
      // A nounwind call (not a tail call: its frame is gone) that the control
      // flow reaches in another state than the layout one takes the flow
      // state (null state when that is the base).
      bool NoUnwindCall =
          EntryStates && !VisitingInvoke && !MayThrow && MI.isCall();
      bool NoUnwindElsewhere = NoUnwindCall && !MI.isReturn() &&
                               FlowState != LastStateChange.NewState;
      // The call runs in CallFlowState; a destructor call ends its scope.
      int CallFlowState = FlowState;
      if (NoUnwindCall)
        FlowState = popAtCleanupCall(EHInfo, FlowState, MI);
      if (LastStateChange.NewState != BaseState &&
          (MayThrow || NoUnwindElsewhere)) {
        // Indicate a change of state to the null state.  We don't have
        // start/end EH labels handy but the caller won't expect them for
        // null state regions.
        // openrt F90: a nounwind call reached in another non-base state (after
        // an inner try, `try { try { g(0); } catch (double) {} cf(1); } catch
        // (int)`: the catchret brings the outer try's state, the layout the
        // inner one) takes that state, from the same label: nothing between
        // the previous invoke's end and the call can throw. The label stays
        // current; a later change there (a may-throw call, the end of the
        // range) lands on the same IP and the consumer keeps the later entry.
        // openrt F100: the previous state ends after the last nounwind call
        // that ran in it (endLabel), and the new one runs through this call.
        int NewState = BaseState;
        if (NoUnwindElsewhere && CallFlowState != UnknownFlowState)
          NewState = CallFlowState;
        LastStateChange.PreviousEndLabel = endLabel();
        LastStateChange.NewStartLabel = nullptr;
        LastStateChange.NewState = NewState;
        LastStateChange.AtNoUnwindCall = !MayThrow;
        if (NewState == BaseState) {
          CurrentEndLabel = nullptr;
          CurrentEndCall = nullptr;
        } else if (FlowState == CallFlowState) {
          CurrentEndCall = &MI;
        }
        // Don't re-visit this instr on the next scan
        ++MBBI;
        return *this;
      }

      // A destructor call that ends its scope (FlowState moved) is left out:
      // the state ends before it, as in cl's table.
      if (Labeler && NoUnwindCall && !MI.isReturn() &&
          FlowState == CallFlowState) {
        int CallState =
            CallFlowState == UnknownFlowState ? BaseState : CallFlowState;
        if (CallState == LastStateChange.NewState) {
          // openrt F100: a nounwind call in the current state extends it.
          if (CallState != BaseState)
            CurrentEndCall = &MI;
        } else if (LastStateChange.NewState == BaseState && CallState >= 0) {
          // openrt F100: the control flow brings a state to a nounwind call
          // that the layout reaches in the base state (its block is laid out
          // after a block that ends in the base state). There is no previous
          // end label to start from: the state starts at the call and ends
          // after it. Without a planned label the call stays in the base
          // state.
          MCSymbol *Pre = Labeler->get(&MI, /*Post=*/false);
          MCSymbol *Post = Pre ? Labeler->get(&MI, /*Post=*/true) : nullptr;
          if (Pre && Post) {
            LastStateChange.PreviousEndLabel = nullptr;
            LastStateChange.NewStartLabel = Pre;
            LastStateChange.NewState = CallState;
            LastStateChange.AtNoUnwindCall = true;
            CurrentEndLabel = Post;
            CurrentEndCall = &MI;
            // Don't re-visit this instr on the next scan
            ++MBBI;
            return *this;
          }
        }
      }

      // All other state changes are at EH labels before/after invokes.
      if (!MI.isEHLabel())
        continue;
      MCSymbol *Label = MI.getOperand(0).getMCSymbol();
      if (Label == CurrentEndLabel) {
        VisitingInvoke = false;
        continue;
      }
      auto InvokeMapIter = EHInfo.LabelToStateMap.find(Label);
      // Ignore EH labels that aren't the ones inserted before an invoke
      if (InvokeMapIter == EHInfo.LabelToStateMap.end())
        continue;
      auto &StateAndEnd = InvokeMapIter->second;
      int NewState = StateAndEnd.first;
      FlowState = NewState;
      // Keep track of the fact that we're between EH start/end labels so
      // we know not to treat the inoke we'll see as unwinding to caller.
      VisitingInvoke = true;
      CurrentEndCall = nullptr;
      if (NewState == LastStateChange.NewState) {
        // The state isn't actually changing here.  Record the new end and
        // keep going.
        CurrentEndLabel = StateAndEnd.second;
        continue;
      }
      // Found a state change to report
      LastStateChange.PreviousEndLabel = CurrentEndLabel;
      LastStateChange.NewStartLabel = Label;
      LastStateChange.NewState = NewState;
      LastStateChange.AtNoUnwindCall = false;
      // Start keeping track of the new current end
      CurrentEndLabel = StateAndEnd.second;
      // Don't re-visit this instr on the next scan
      ++MBBI;
      return *this;
    }
  }
  // Iteration hit the end of the block range.
  if (LastStateChange.NewState != BaseState) {
    // Report the end of the last new state
    LastStateChange.PreviousEndLabel = endLabel(/*AtRangeEnd=*/true);
    LastStateChange.NewStartLabel = nullptr;
    LastStateChange.NewState = BaseState;
    LastStateChange.AtNoUnwindCall = false;
    // Leave CurrentEndLabel non-null to distinguish this state from end.
    assert(CurrentEndLabel != nullptr);
    return *this;
  }
  // We've reported all state changes and hit the end state.
  CurrentEndLabel = nullptr;
  return *this;
}

/// openrt F100: plan the labels the C++ ip2state table needs at nounwind calls
/// (NoUnwindCallLabeler). Runs before the function body is printed, on the
/// final layout, over the ranges and base states the table builders use
/// (computeIP2StateTable, computeIP2StateTableForFunclet): the iterator asks
/// for a label exactly where a builder will use one.
static void planNoUnwindCallLabels(AsmPrinter *Asm, bool IsFH4) {
  MachineFunction &MF = *Asm->MF;
  WinEHFuncInfo *FuncInfo = MF.getWinEHFuncInfo();
  if (!FuncInfo)
    return;
  FuncInfo->NoUnwindCallLabels.clear();
  // No invoke label, no state: every call runs in the base state.
  if (FuncInfo->LabelToStateMap.empty() || FuncInfo->CxxUnwindMap.empty())
    return;
  // /EHa: the scope intrinsics give the states their exact ranges; the table
  // stays as it was.
  if (isAsynchEHFunction(MF.getFunction()))
    return;

  BlockEntryStates EntryStates;
  computeBlockEntryStates(MF, *FuncInfo, EntryStates);
  NoUnwindCallLabeler Labeler(*FuncInfo);
  Labeler.PlanInfo = FuncInfo;
  Labeler.PlanMF = &MF;
  Labeler.Ctx = &Asm->OutContext;
  // openrt F98: the FH3 table keeps the reset at the end of a range (FH4 drops
  // it when nothing after it may throw). It sat at the end label of the last
  // invoke, so a nounwind call after that invoke ran in the base state
  // although it is reached in the invoke's state: `D d(1); g(0); cf(1);`
  // under /d2FH4- skipped ~D when cf threw, `try { g(0); cf(1); } catch (int)`
  // terminated (cl: 101, 1000; its table resets at the nop after `call cf`).
  // The reset now starts after the last nounwind call that ran in the state.
  Labeler.LabelRangeEnd = !IsFH4;

  const MachineFunction &CMF = MF;
  for (MachineFunction::const_iterator FuncletStart = CMF.begin(),
                                       FuncletEnd = CMF.begin(),
                                       End = CMF.end();
       FuncletStart != End; FuncletStart = FuncletEnd) {
    while (++FuncletEnd != End)
      if (FuncletEnd->isEHFuncletEntry())
        break;
    if (FuncletStart->isCleanupFuncletEntry())
      continue;
    // FH4 walks every record from the null state, FH3 a catch funclet from
    // its base state.
    int BaseState = NullState;
    if (!IsFH4 && FuncletStart != CMF.begin()) {
      const BasicBlock *BB = FuncletStart->getBasicBlock();
      const auto *FuncletPad =
          BB ? dyn_cast<FuncletPadInst>(BB->getFirstNonPHIIt()) : nullptr;
      auto It = FuncletPad ? FuncInfo->FuncletBaseStateMap.find(FuncletPad)
                           : FuncInfo->FuncletBaseStateMap.end();
      if (It == FuncInfo->FuncletBaseStateMap.end())
        continue;
      BaseState = It->second;
    }
    for (const auto &StateChange : InvokeStateChangeIterator::range(
             *FuncInfo, FuncletStart, FuncletEnd, BaseState, &EntryStates,
             &Labeler))
      (void)StateChange;
  }
}

/// Emit the language-specific data that __C_specific_handler expects.  This
/// handler lives in the x64 Microsoft C runtime and allows catching or cleaning
/// up after faults with __try, __except, and __finally.  The typeinfo values
/// are not really RTTI data, but pointers to filter functions that return an
/// integer (1, 0, or -1) indicating how to handle the exception. For __finally
/// blocks and other cleanups, the landing pad label is zero, and the filter
/// function is actually a cleanup handler with the same prototype.  A catch-all
/// entry is modeled with a null filter function field and a non-zero landing
/// pad label.
///
/// Possible filter function return values:
///   EXCEPTION_EXECUTE_HANDLER (1):
///     Jump to the landing pad label after cleanups.
///   EXCEPTION_CONTINUE_SEARCH (0):
///     Continue searching this table or continue unwinding.
///   EXCEPTION_CONTINUE_EXECUTION (-1):
///     Resume execution at the trapping PC.
///
/// Inferred table structure:
///   struct Table {
///     int NumEntries;
///     struct Entry {
///       imagerel32 LabelStart;       // Inclusive
///       imagerel32 LabelEnd;         // Exclusive
///       imagerel32 FilterOrFinally;  // One means catch-all.
///       imagerel32 LabelLPad;        // Zero means __finally.
///     } Entries[NumEntries];
///   };
void WinException::emitCSpecificHandlerTable(const MachineFunction *MF) {
  auto &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();

  bool VerboseAsm = OS.isVerboseAsm();
  auto AddComment = [&](const Twine &Comment) {
    if (VerboseAsm)
      OS.AddComment(Comment);
  };

  if (!isAArch64) {
    // Emit a label assignment with the SEH frame offset so we can use it for
    // llvm.eh.recoverfp.
    StringRef FLinkageName =
        GlobalValue::dropLLVMManglingEscape(MF->getFunction().getName());
    MCSymbol *ParentFrameOffset =
        Ctx.getOrCreateParentFrameOffsetSymbol(FLinkageName);
    const MCExpr *MCOffset =
        MCConstantExpr::create(FuncInfo.SEHSetFrameOffset, Ctx);
    Asm->OutStreamer->emitAssignment(ParentFrameOffset, MCOffset);
  }

  // Use the assembler to compute the number of table entries through label
  // difference and division.
  MCSymbol *TableBegin =
      Ctx.createTempSymbol("lsda_begin", /*AlwaysAddSuffix=*/true);
  MCSymbol *TableEnd =
      Ctx.createTempSymbol("lsda_end", /*AlwaysAddSuffix=*/true);
  const MCExpr *LabelDiff = getOffset(TableEnd, TableBegin);
  const MCExpr *EntrySize = MCConstantExpr::create(16, Ctx);
  const MCExpr *EntryCount = MCBinaryExpr::createDiv(LabelDiff, EntrySize, Ctx);
  AddComment("Number of call sites");
  OS.emitValue(EntryCount, 4);

  OS.emitLabel(TableBegin);

  // _local_unwind call sites first: the runtime stops at the first entry that
  // contains the resume target, and these must run before any enclosing one.
  for (const SEHLocalUnwindSite &Site : FuncInfo.SEHLocalUnwindSites) {
    AddComment("LabelStart");
    OS.emitValue(getLabel(Site.Begin), 4);
    AddComment("LabelEnd");
    OS.emitValue(getLabel(Site.End), 4);
    AddComment("FinallyFunclet");
    OS.emitValue(create32bitRef(getMCSymbolForMBB(Asm, Site.Funclet)), 4);
    AddComment("Null");
    OS.emitValue(MCConstantExpr::create(0, Ctx), 4);
  }

  // Iterate over all the invoke try ranges. Unlike MSVC, LLVM currently only
  // models exceptions from invokes. LLVM also allows arbitrary reordering of
  // the code, so our tables end up looking a bit different. Rather than
  // trying to match MSVC's tables exactly, we emit a denormalized table.  For
  // each range of invokes in the same state, we emit table entries for all
  // the actions that would be taken in that state. This means our tables are
  // slightly bigger, which is OK.
  const MCSymbol *LastStartLabel = nullptr;
  int LastEHState = -1;
  // Break out before we enter into a finally funclet.
  // FIXME: We need to emit separate EH tables for cleanups.
  MachineFunction::const_iterator End = MF->end();
  MachineFunction::const_iterator Stop = std::next(MF->begin());
  while (Stop != End && !Stop->isEHFuncletEntry())
    ++Stop;
  for (const auto &StateChange :
       InvokeStateChangeIterator::range(FuncInfo, MF->begin(), Stop)) {
    // Emit all the actions for the state we just transitioned out of
    // if it was not the null state
    if (LastEHState != -1)
      emitSEHActionsForRange(FuncInfo, LastStartLabel,
                             StateChange.PreviousEndLabel, LastEHState);
    LastStartLabel = StateChange.NewStartLabel;
    LastEHState = StateChange.NewState;
  }

  OS.emitLabel(TableEnd);
}

void WinException::emitSEHActionsForRange(const WinEHFuncInfo &FuncInfo,
                                          const MCSymbol *BeginLabel,
                                          const MCSymbol *EndLabel, int State) {
  auto &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  bool VerboseAsm = OS.isVerboseAsm();
  auto AddComment = [&](const Twine &Comment) {
    if (VerboseAsm)
      OS.AddComment(Comment);
  };

  assert(BeginLabel && EndLabel);
  while (State != -1) {
    const SEHUnwindMapEntry &UME = FuncInfo.SEHUnwindMap[State];
    const MCExpr *FilterOrFinally;
    const MCExpr *ExceptOrNull;
    auto *Handler = cast<MachineBasicBlock *>(UME.Handler);
    if (UME.IsFinally) {
      FilterOrFinally = create32bitRef(getMCSymbolForMBB(Asm, Handler));
      ExceptOrNull = MCConstantExpr::create(0, Ctx);
    } else {
      // For an except, the filter can be 1 (catch-all) or a function
      // label.
      FilterOrFinally = UME.Filter ? create32bitRef(UME.Filter)
                                   : MCConstantExpr::create(1, Ctx);
      ExceptOrNull = create32bitRef(Handler->getSymbol());
    }

    AddComment("LabelStart");
    OS.emitValue(getLabel(BeginLabel), 4);
    AddComment("LabelEnd");
    OS.emitValue(getLabel(EndLabel), 4);
    AddComment(UME.IsFinally ? "FinallyFunclet" : UME.Filter ? "FilterFunction"
                                                             : "CatchAll");
    OS.emitValue(FilterOrFinally, 4);
    AddComment(UME.IsFinally ? "Null" : "ExceptionHandler");
    OS.emitValue(ExceptOrNull, 4);

    assert(UME.ToState < State && "states should decrease");
    State = UME.ToState;
  }
}

void WinException::emitCXXFrameHandler3Table(const MachineFunction *MF) {
  const Function &F = MF->getFunction();
  auto &OS = *Asm->OutStreamer;
  const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();

  StringRef FuncLinkageName = GlobalValue::dropLLVMManglingEscape(F.getName());

  SmallVector<std::pair<const MCExpr *, int>, 4> IPToStateTable;
  MCSymbol *FuncInfoXData = nullptr;
  if (shouldEmitPersonality) {
    // If we're 64-bit, emit a pointer to the C++ EH data, and build a map from
    // IPs to state numbers.
    FuncInfoXData =
        Asm->OutContext.getOrCreateSymbol(Twine("$cppxdata$", FuncLinkageName));
    computeIP2StateTable(MF, FuncInfo, IPToStateTable);
  } else {
    FuncInfoXData = Asm->OutContext.getOrCreateLSDASymbol(FuncLinkageName);
  }

  int UnwindHelpOffset = 0;
  // TODO: The check for UnwindHelpFrameIdx against max() below (and the
  // second check further below) can be removed if MS C++ unwinding is
  // implemented for ARM, when test/CodeGen/ARM/Windows/wineh-basic.ll
  // passes without the check.
  if (Asm->MAI.usesWindowsCFI() &&
      FuncInfo.UnwindHelpFrameIdx != std::numeric_limits<int>::max())
    UnwindHelpOffset =
        getFrameIndexOffset(FuncInfo.UnwindHelpFrameIdx, FuncInfo);

  // The local symbols of the tables have MSVC's names. On 32-bit x86 these are
  // others than on the 64-bit targets, and end in the function's symbol as the
  // object file has it.
  const bool IsX86 = Asm->TM.getTargetTriple().getArch() == Triple::x86;
  StringRef FuncSymName = Asm->getSymbol(&F)->getName();
  MCSymbol *UnwindMapXData = nullptr;
  MCSymbol *TryBlockMapXData = nullptr;
  MCSymbol *IPToStateXData = nullptr;
  if (!FuncInfo.CxxUnwindMap.empty())
    UnwindMapXData = Asm->OutContext.getOrCreateSymbol(
        IsX86 ? Twine("__unwindtable$", FuncSymName)
              : Twine("$stateUnwindMap$", FuncLinkageName));
  if (!FuncInfo.TryBlockMap.empty())
    TryBlockMapXData = Asm->OutContext.getOrCreateSymbol(
        IsX86 ? Twine("__tryblocktable$", FuncSymName)
              : Twine("$tryMap$", FuncLinkageName));
  if (!IPToStateTable.empty())
    IPToStateXData =
        Asm->OutContext.getOrCreateSymbol(Twine("$ip2state$", FuncLinkageName));

  bool VerboseAsm = OS.isVerboseAsm();
  auto AddComment = [&](const Twine &Comment) {
    if (VerboseAsm)
      OS.AddComment(Comment);
  };

  // FuncInfo {
  //   uint32_t           MagicNumber
  //   int32_t            MaxState;
  //   UnwindMapEntry    *UnwindMap;
  //   uint32_t           NumTryBlocks;
  //   TryBlockMapEntry  *TryBlockMap;
  //   uint32_t           IPMapEntries; // always 0 for x86
  //   IPToStateMapEntry *IPToStateMap; // always 0 for x86
  //   uint32_t           UnwindHelp;   // non-x86 only
  //   ESTypeList        *ESTypeList;
  //   int32_t            EHFlags;
  // }
  // EHFlags & 1 -> Synchronous exceptions only, no async exceptions.
  // EHFlags & 2 -> ???
  // EHFlags & 4 -> The function is noexcept(true), unwinding can't continue.
  OS.emitValueToAlignment(Align(4));
  if (IsX86)
    OS.emitLabel(Asm->OutContext.getOrCreateSymbol(
        Twine("__ehfuncinfo$", FuncSymName)));
  OS.emitLabel(FuncInfoXData);

  AddComment("MagicNumber");
  OS.emitInt32(0x19930522);

  AddComment("MaxState");
  OS.emitInt32(FuncInfo.CxxUnwindMap.size());

  AddComment("UnwindMap");
  OS.emitValue(create32bitRef(UnwindMapXData), 4);

  AddComment("NumTryBlocks");
  OS.emitInt32(FuncInfo.TryBlockMap.size());

  AddComment("TryBlockMap");
  OS.emitValue(create32bitRef(TryBlockMapXData), 4);

  AddComment("IPMapEntries");
  OS.emitInt32(IPToStateTable.size());

  AddComment("IPToStateXData");
  OS.emitValue(create32bitRef(IPToStateXData), 4);

  if (Asm->MAI.usesWindowsCFI() &&
      FuncInfo.UnwindHelpFrameIdx != std::numeric_limits<int>::max()) {
    AddComment("UnwindHelp");
    OS.emitInt32(UnwindHelpOffset);
  }

  AddComment("ESTypeList");
  OS.emitInt32(0);

  AddComment("EHFlags");
  // Clang -fms-eh-no-unwind: structured exceptions reach catch (...) too.
  if (MMI->getModule()->getModuleFlag("eh-asynch") ||
      MF->getFunction().hasFnAttribute("ms-eh-no-unwind")) {
    OS.emitInt32(0);
  } else {
    OS.emitInt32(1);
  }

  // UnwindMapEntry {
  //   int32_t ToState;
  //   void  (*Action)();
  // };
  if (UnwindMapXData) {
    OS.emitLabel(UnwindMapXData);
    for (const CxxUnwindMapEntry &UME : FuncInfo.CxxUnwindMap) {
      MCSymbol *CleanupSym = getFuncletSymbol(
          dyn_cast_if_present<MachineBasicBlock *>(UME.Cleanup));
      AddComment("ToState");
      OS.emitInt32(UME.ToState);

      AddComment("Action");
      OS.emitValue(create32bitRef(CleanupSym), 4);
    }
  }

  // TryBlockMap {
  //   int32_t      TryLow;
  //   int32_t      TryHigh;
  //   int32_t      CatchHigh;
  //   int32_t      NumCatches;
  //   HandlerType *HandlerArray;
  // };
  if (TryBlockMapXData) {
    OS.emitLabel(TryBlockMapXData);
    // MSVC numbers the handler arrays of an x86 function (__catchsym$f$N)
    // after its catch handlers, the ends of its try blocks and its unwind
    // funclets.
    size_t CatchSymBase = 0;
    if (IsX86) {
      for (const WinEHTryBlockMapEntry &TBME : FuncInfo.TryBlockMap)
        CatchSymBase += TBME.HandlerArray.size() + 1;
      SmallPtrSet<const MachineBasicBlock *, 4> Cleanups;
      for (const CxxUnwindMapEntry &UME : FuncInfo.CxxUnwindMap)
        if (const auto *MBB =
                dyn_cast_if_present<MachineBasicBlock *>(UME.Cleanup))
          Cleanups.insert(MBB);
      CatchSymBase += Cleanups.size();
    }
    SmallVector<MCSymbol *, 1> HandlerMaps;
    for (size_t I = 0, E = FuncInfo.TryBlockMap.size(); I != E; ++I) {
      const WinEHTryBlockMapEntry &TBME = FuncInfo.TryBlockMap[I];

      MCSymbol *HandlerMapXData = nullptr;
      if (!TBME.HandlerArray.empty())
        HandlerMapXData = Asm->OutContext.getOrCreateSymbol(
            IsX86 ? "__catchsym$" + FuncSymName + "$" + Twine(CatchSymBase + I)
                  : "$handlerMap$" + Twine(I) + "$" + FuncLinkageName);
      HandlerMaps.push_back(HandlerMapXData);

      // TBMEs should form intervals.
      assert(0 <= TBME.TryLow && "bad trymap interval");
      assert(TBME.TryLow <= TBME.TryHigh && "bad trymap interval");
      assert(TBME.TryHigh < TBME.CatchHigh && "bad trymap interval");
      assert(TBME.CatchHigh < int(FuncInfo.CxxUnwindMap.size()) &&
             "bad trymap interval");

      AddComment("TryLow");
      OS.emitInt32(TBME.TryLow);

      AddComment("TryHigh");
      OS.emitInt32(TBME.TryHigh);

      AddComment("CatchHigh");
      OS.emitInt32(TBME.CatchHigh);

      AddComment("NumCatches");
      OS.emitInt32(TBME.HandlerArray.size());

      AddComment("HandlerArray");
      OS.emitValue(create32bitRef(HandlerMapXData), 4);
    }

    // All funclets use the same parent frame offset currently.
    unsigned ParentFrameOffset = 0;
    if (shouldEmitPersonality) {
      const TargetFrameLowering *TFI = MF->getSubtarget().getFrameLowering();
      ParentFrameOffset = TFI->getWinEHParentFrameOffset(*MF);
    }

    for (size_t I = 0, E = FuncInfo.TryBlockMap.size(); I != E; ++I) {
      const WinEHTryBlockMapEntry &TBME = FuncInfo.TryBlockMap[I];
      MCSymbol *HandlerMapXData = HandlerMaps[I];
      if (!HandlerMapXData)
        continue;
      // HandlerType {
      //   int32_t         Adjectives;
      //   TypeDescriptor *Type;
      //   int32_t         CatchObjOffset;
      //   void          (*Handler)();
      //   int32_t         ParentFrameOffset; // x64 and AArch64 only
      // };
      OS.emitLabel(HandlerMapXData);
      for (const WinEHHandlerType &HT : TBME.HandlerArray) {
        // Get the frame escape label with the offset of the catch object. If
        // the index is INT_MAX, then there is no catch object, and we should
        // emit an offset of zero, indicating that no copy will occur.
        const MCExpr *FrameAllocOffsetRef = nullptr;
        if (HT.CatchObj.FrameIndex != INT_MAX) {
          int Offset = getFrameIndexOffset(HT.CatchObj.FrameIndex, FuncInfo);
          assert(Offset != 0 && "Illegal offset for catch object!");
          FrameAllocOffsetRef = MCConstantExpr::create(Offset, Asm->OutContext);
        } else {
          FrameAllocOffsetRef = MCConstantExpr::create(0, Asm->OutContext);
        }

        MCSymbol *HandlerSym = getFuncletSymbol(
            dyn_cast_if_present<MachineBasicBlock *>(HT.Handler));

        AddComment("Adjectives");
        OS.emitInt32(HT.Adjectives);

        AddComment("Type");
        OS.emitValue(create32bitRef(HT.TypeDescriptor), 4);

        AddComment("CatchObjOffset");
        OS.emitValue(FrameAllocOffsetRef, 4);

        AddComment("Handler");
        OS.emitValue(create32bitRef(HandlerSym), 4);

        if (shouldEmitPersonality) {
          AddComment("ParentFrameOffset");
          OS.emitInt32(ParentFrameOffset);
        }
      }
    }
  }

  // IPToStateMapEntry {
  //   void   *IP;
  //   int32_t State;
  // };
  if (IPToStateXData) {
    OS.emitLabel(IPToStateXData);
    for (auto &IPStatePair : IPToStateTable) {
      AddComment("IP");
      OS.emitValue(IPStatePair.first, 4);
      AddComment("ToState");
      OS.emitInt32(IPStatePair.second);
    }
  }
}

static MCSymbol *getFH4TableSymbol(AsmPrinter *Asm, const MachineFunction &MF,
                                   const MachineBasicBlock *Funclet,
                                   StringRef Prefix, int Index = -1) {
  StringRef Name =
      GlobalValue::dropLLVMManglingEscape(MF.getFunction().getName());
  if (Funclet && Funclet->isEHFuncletEntry()) {
    if (Index >= 0)
      return Asm->OutContext.getOrCreateSymbol(
          (Twine(Prefix) + Twine(Index) + "$catch$" +
           Twine(Funclet->getNumber()) + "$" + Name)
              .str());
    return Asm->OutContext.getOrCreateSymbol(
        (Twine(Prefix) + "catch$" + Twine(Funclet->getNumber()) + "$" + Name)
            .str());
  }
  if (Index >= 0)
    return Asm->OutContext.getOrCreateSymbol(
        (Twine(Prefix) + Twine(Index) + "$" + Name).str());
  return Asm->OutContext.getOrCreateSymbol((Twine(Prefix) + Name).str());
}

void WinException::emitCXXFrameHandler4Table(const MachineFunction *MF) {
  const Function &F = MF->getFunction();
  const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;

  struct Record {
    const MachineBasicBlock *Funclet = nullptr;
    SmallVector<std::pair<const MCSymbol *, int>, 4> IPMap;
    SmallVector<unsigned, 2> TryMapIndices;
    int MaxState = -1;
    MCSymbol *FuncInfoSym = nullptr;
    MCSymbol *UnwindMapSym = nullptr;
    MCSymbol *TryMapSym = nullptr;
    MCSymbol *IPMapSym = nullptr;
  };

  SmallVector<Record, 3> Records;
  Records.emplace_back().Funclet = &MF->front();
  for (const MachineBasicBlock &MBB : *MF)
    if (MBB.isEHFuncletEntry() && !MBB.isCleanupFuncletEntry() &&
        funcletNeedsFH4Handler(MBB, FuncInfo))
      Records.emplace_back().Funclet = &MBB;

  auto LastOwnedState = [&](const Record &R, int Limit) {
    int Last = -1;
    Limit = std::min(Limit, int(FuncInfo.CxxUnwindMap.size()) - 1);
    for (int I = 0; I <= Limit; ++I)
      if (isOwnedBy(FuncInfo.CxxUnwindMap[I].Owner, R.Funclet))
        Last = I;
    return Last;
  };

  for (Record &R : Records) {
    if (R.Funclet->isEHFuncletEntry())
      R.MaxState = 0;
    computeIP2StateTableForFunclet(MF, FuncInfo, R.Funclet, R.IPMap);
    // cl never emits an empty IPtoStateMap4 for a function: a record with no
    // state (a noexcept function whose calls all run in the null state) gets
    // one null-state entry at the function start.
    if (R.IPMap.empty() && !R.Funclet->isEHFuncletEntry())
      R.IPMap.emplace_back(Asm->getFunctionBegin(), NullState);
    for (const auto &Entry : R.IPMap)
      R.MaxState = std::max(R.MaxState, Entry.second);

    for (unsigned I = 0; I != FuncInfo.CxxUnwindMap.size(); ++I)
      if (isOwnedBy(FuncInfo.CxxUnwindMap[I].Owner, R.Funclet))
        R.MaxState = std::max(R.MaxState, int(I));
    for (const CxxUnwindMapEntry4Override &Override :
         FuncInfo.CxxUnwindMap4Overrides)
      if (isOwnedBy(Override.Entry.Owner, R.Funclet))
        R.MaxState = std::max(R.MaxState, Override.State);

    for (unsigned I = 0; I != FuncInfo.TryBlockMap.size(); ++I) {
      const WinEHTryBlockMapEntry &TBME = FuncInfo.TryBlockMap[I];
      if (!isOwnedBy(TBME.Owner, R.Funclet))
        continue;
      R.TryMapIndices.push_back(I);
      R.MaxState = std::max(R.MaxState, LastOwnedState(R, TBME.CatchHigh));
    }

    R.FuncInfoSym = getFH4FuncInfoSymbol(Asm, *MF, R.Funclet);
    if (R.MaxState >= 0)
      R.UnwindMapSym =
          getFH4TableSymbol(Asm, *MF, R.Funclet, "$stateUnwindMap$");
    if (!R.TryMapIndices.empty())
      R.TryMapSym = getFH4TableSymbol(Asm, *MF, R.Funclet, "$tryMap$");
    R.IPMapSym = getFH4TableSymbol(Asm, *MF, R.Funclet, "$ip2state$");
  }

  bool VerboseAsm = OS.isVerboseAsm();
  auto AddComment = [&](const Twine &Comment) {
    if (VerboseAsm)
      OS.AddComment(Comment);
  };

  OS.emitValueToAlignment(Align(4));
  for (Record &R : Records) {
    const MCSymbol *RecordStart = R.Funclet->isEHFuncletEntry()
                                      ? getMCSymbolForMBB(Asm, R.Funclet)
                                      : Asm->getFunctionBegin();

    // IPtoStateMap4: count, followed by function-relative, delta-encoded IPs
    // and state+1 values.
    OS.emitLabel(R.IPMapSym);
    AddComment("NumIPMapEntries");
    OS.emitWinEH4IntValue(R.IPMap.size());
    const MCSymbol *PreviousIP = RecordStart;
    for (const auto &[IP, State] : R.IPMap) {
      AddComment("IPDelta");
      if (IP == PreviousIP)
        OS.emitWinEH4IntValue(0);
      else
        OS.emitWinEH4Value(getOffset(IP, PreviousIP));
      AddComment("StatePlusOne");
      OS.emitWinEH4IntValue(State + 1);
      PreviousIP = IP;
    }

    SmallVector<MCSymbol *, 2> HandlerMaps;
    HandlerMaps.reserve(R.TryMapIndices.size());
    for (unsigned TryIndex : R.TryMapIndices) {
      const WinEHTryBlockMapEntry &TBME = FuncInfo.TryBlockMap[TryIndex];
      MCSymbol *HandlerMap =
          getFH4TableSymbol(Asm, *MF, R.Funclet, "$handlerMap$", TryIndex);
      HandlerMaps.push_back(HandlerMap);
      OS.emitLabel(HandlerMap);
      AddComment("NumHandlers");
      OS.emitWinEH4IntValue(TBME.HandlerArray.size());

      for (const WinEHHandlerType &HT : TBME.HandlerArray) {
        bool EncodeContinuations = HT.Continuations.size() <= 2;
        bool HasAdjectives = HT.Adjectives != 0;
        bool HasType = HT.TypeDescriptor != nullptr;
        bool HasCatchObj = HT.CatchObj.FrameIndex != INT_MAX;
        bool ContinuationsAreRVA =
            EncodeContinuations &&
            llvm::any_of(
                HT.Continuations, [&](const MBBOrBasicBlock &Continuation) {
                  return cast<MachineBasicBlock *>(Continuation)
                             ->getSectionID() != R.Funclet->getSectionID();
                });
        unsigned ContinuationCount =
            EncodeContinuations ? HT.Continuations.size() : 0;
        uint8_t Header = unsigned(HasAdjectives) | (unsigned(HasType) << 1) |
                         (unsigned(HasCatchObj) << 2) |
                         (unsigned(ContinuationsAreRVA) << 3) |
                         (ContinuationCount << 4);
        AddComment("HandlerTypeHeader");
        OS.emitInt8(Header);
        if (HasAdjectives) {
          AddComment("Adjectives");
          OS.emitWinEH4IntValue(HT.Adjectives);
        }
        if (HasType) {
          AddComment("TypeDescriptor");
          OS.emitValue(create32bitRef(HT.TypeDescriptor), 4);
        }
        if (HasCatchObj) {
          int Offset = getFrameIndexOffset(HT.CatchObj.FrameIndex, FuncInfo);
          assert(Offset >= 0 && "FH4 catch object offset must be unsigned");
          AddComment("CatchObjectOffset");
          OS.emitWinEH4IntValue(Offset);
        }

        MCSymbol *HandlerSym =
            getMCSymbolForMBB(Asm, cast<MachineBasicBlock *>(HT.Handler));
        AddComment("Handler");
        OS.emitValue(create32bitRef(HandlerSym), 4);
        for (const MBBOrBasicBlock &Continuation :
             ArrayRef(HT.Continuations).take_front(ContinuationCount)) {
          const MachineBasicBlock *ContinuationMBB =
              cast<MachineBasicBlock *>(Continuation);
          AddComment("Continuation");
          if (ContinuationsAreRVA)
            OS.emitValue(create32bitRef(ContinuationMBB->getSymbol()), 4);
          else
            OS.emitWinEH4Value(
                getOffset(ContinuationMBB->getSymbol(), RecordStart));
        }
      }
    }

    if (R.TryMapSym) {
      OS.emitLabel(R.TryMapSym);
      AddComment("NumTryBlocks");
      OS.emitWinEH4IntValue(R.TryMapIndices.size());
      for (unsigned J = 0; J != R.TryMapIndices.size(); ++J) {
        const WinEHTryBlockMapEntry &TBME =
            FuncInfo.TryBlockMap[R.TryMapIndices[J]];
        int CatchHigh = LastOwnedState(R, TBME.CatchHigh);
        assert(TBME.TryLow >= 0 && TBME.TryLow <= TBME.TryHigh &&
               TBME.TryHigh < CatchHigh && "bad FH4 trymap interval");
        AddComment("TryLow");
        OS.emitWinEH4IntValue(TBME.TryLow);
        AddComment("TryHigh");
        OS.emitWinEH4IntValue(TBME.TryHigh);
        AddComment("CatchHigh");
        OS.emitWinEH4IntValue(CatchHigh);
        AddComment("HandlerMap");
        OS.emitValue(create32bitRef(HandlerMaps[J]), 4);
      }
    }

    if (R.UnwindMapSym) {
      OS.emitLabel(R.UnwindMapSym);
      AddComment("NumUnwindEntries");
      OS.emitWinEH4IntValue(R.MaxState + 1);
      MCSymbol *EntriesBegin = Asm->createTempSymbol("fh4_uw_begin");
      OS.emitLabel(EntriesBegin);
      SmallVector<MCSymbol *, 8> EntryLabels(R.MaxState + 1);
      EntryLabels[0] = EntriesBegin;
      for (int I = 0; I <= R.MaxState; ++I) {
        if (I != 0) {
          EntryLabels[I] = Asm->createTempSymbol("fh4_uw_entry");
          OS.emitLabel(EntryLabels[I]);
        }
        CxxUnwindMapEntry UME = getFH4UnwindEntry(FuncInfo, R.Funclet, I);
        assert(UME.ToState < I && "FH4 unwind states must decrease");
        const MCExpr *BackOffset =
            UME.ToState < 0
                ? getOffsetPlusOne(EntryLabels[I], EntriesBegin)
                : getOffset(EntryLabels[I], EntryLabels[UME.ToState]);
        unsigned Type = unsigned(UME.Type);
        const MCExpr *Packed = MCBinaryExpr::createAdd(
            MCBinaryExpr::createMul(BackOffset, MCConstantExpr::create(4, Ctx),
                                    Ctx),
            MCConstantExpr::create(Type, Ctx), Ctx);
        AddComment("UnwindEntry");
        OS.emitWinEH4Value(Packed);
        if (Type != unsigned(CxxUnwindMapEntry::ActionType::NoUW)) {
          AddComment("UnwindAction");
          if (Type == unsigned(CxxUnwindMapEntry::ActionType::Cleanup) &&
              UME.Action) {
            // Direct RVA action, no object (terminate state).
            OS.emitValue(create32bitRef(UME.Action), 4);
          } else if (Type ==
                     unsigned(CxxUnwindMapEntry::ActionType::Cleanup)) {
            MCSymbol *Cleanup =
                getMCSymbolForMBB(Asm, cast<MachineBasicBlock *>(UME.Cleanup));
            OS.emitValue(create32bitRef(Cleanup), 4);
          } else {
            OS.emitValue(create32bitRef(UME.Action), 4);
            int Offset = getFrameIndexOffset(UME.Object.FrameIndex, FuncInfo);
            assert(Offset >= 0 && "FH4 destructor object offset is unsigned");
            AddComment("UnwindObject");
            OS.emitWinEH4IntValue(Offset);
          }
        }
      }
    }

    uint8_t Header = 0;
    if (R.Funclet->isEHFuncletEntry())
      Header |= 1u << 0;
    if (R.UnwindMapSym)
      Header |= 1u << 3;
    if (R.TryMapSym)
      Header |= 1u << 4;
    if (!MMI->getModule()->getModuleFlag("eh-asynch") &&
        !F.hasFnAttribute("ms-eh-no-unwind"))
      Header |= 1u << 5;
    if (F.hasFnAttribute(MSVCXXEH4NoexceptAttr))
      Header |= 1u << 6;

    OS.emitLabel(R.FuncInfoSym);
    AddComment("FuncInfo4Header");
    OS.emitInt8(Header);
    if (R.UnwindMapSym) {
      AddComment("UnwindMap");
      OS.emitValue(create32bitRef(R.UnwindMapSym), 4);
    }
    if (R.TryMapSym) {
      AddComment("TryBlockMap");
      OS.emitValue(create32bitRef(R.TryMapSym), 4);
    }
    AddComment("IPToStateMap");
    OS.emitValue(create32bitRef(R.IPMapSym), 4);
    if (R.Funclet->isEHFuncletEntry()) {
      const TargetFrameLowering *TFI = MF->getSubtarget().getFrameLowering();
      AddComment("ParentFrameOffset");
      OS.emitWinEH4IntValue(TFI->getWinEHParentFrameOffset(*MF));
    }
  }
}

void WinException::computeIP2StateTableForFunclet(
    const MachineFunction *MF, const WinEHFuncInfo &FuncInfo,
    const MachineBasicBlock *RequestedFunclet,
    SmallVectorImpl<std::pair<const MCSymbol *, int>> &IPToStateTable) {
  auto FuncletStart = MF->begin();
  while (FuncletStart != MF->end() && &*FuncletStart != RequestedFunclet)
    ++FuncletStart;
  assert(FuncletStart != MF->end() && "funclet is not in its MachineFunction");

  auto FuncletEnd = FuncletStart;
  while (++FuncletEnd != MF->end() && !FuncletEnd->isEHFuncletEntry())
    ;

  BlockEntryStates EntryStates;
  computeBlockEntryStates(*MF, FuncInfo, EntryStates);
  NoUnwindCallLabeler Labeler(FuncInfo);
  bool LastAtNoUnwindCall = false;
  for (const auto &StateChange : InvokeStateChangeIterator::range(
           FuncInfo, FuncletStart, FuncletEnd, NullState, &EntryStates,
           &Labeler)) {
    const MCSymbol *ChangeLabel = StateChange.NewStartLabel;
    if (!ChangeLabel)
      ChangeLabel = StateChange.PreviousEndLabel;
    IPToStateTable.emplace_back(ChangeLabel, StateChange.NewState);
    LastAtNoUnwindCall = StateChange.AtNoUnwindCall;
  }

  // The iterator reports a final reset at the end of the funclet. When nothing
  // after it can throw, FH4 does not need that entry (and MSVC omits it). But
  // the iterator reports a reset in the same form before a call that unwinds
  // to the caller (no EH label, e.g. a noreturn _Xran placed after the last
  // invoke); dropping that one leaves the call in the previous invoke's state,
  // and unwinding through it then destroys objects that were never built.
  auto MayThrowAfterReset = [&] {
    const MCSymbol *ResetLabel = IPToStateTable.back().first;
    bool PastReset = false;
    for (auto MBB = FuncletStart; MBB != FuncletEnd; ++MBB)
      for (const MachineInstr &MI : *MBB) {
        if (!PastReset) {
          // openrt F100: the reset may sit after a nounwind call (its
          // post-instruction symbol) or at one (pre-instruction symbol; the
          // call itself is then after the reset).
          if ((MI.isEHLabel() &&
               MI.getOperand(0).getMCSymbol() == ResetLabel) ||
              MI.getPostInstrSymbol() == ResetLabel) {
            PastReset = true;
            continue;
          }
          if (MI.getPreInstrSymbol() != ResetLabel)
            continue;
          PastReset = true;
        }
        // A tail call (call + return) leaves this frame first: its callee
        // unwinds from the caller's frame (cl: no reset before jmp g).
        if (MI.isCall() && !MI.isReturn() &&
            !isNoUnwindCall(MI, &EntryStates))
          return true;
      }
    return false;
  };
  if (!IPToStateTable.empty() && IPToStateTable.back().second == NullState &&
      !LastAtNoUnwindCall && !MayThrowAfterReset())
    IPToStateTable.pop_back();
  // openrt F90: two changes at one label (a nounwind call that took its flow
  // state at the previous invoke's end label, then a reset there): the later
  // one holds.
  for (size_t I = 1; I < IPToStateTable.size();) {
    if (IPToStateTable[I].first == IPToStateTable[I - 1].first)
      IPToStateTable.erase(IPToStateTable.begin() + (I - 1));
    else
      ++I;
  }
}

void WinException::computeIP2StateTable(
    const MachineFunction *MF, const WinEHFuncInfo &FuncInfo,
    SmallVectorImpl<std::pair<const MCExpr *, int>> &IPToStateTable) {
  BlockEntryStates EntryStates;
  computeBlockEntryStates(*MF, FuncInfo, EntryStates);
  NoUnwindCallLabeler Labeler(FuncInfo);

  for (MachineFunction::const_iterator FuncletStart = MF->begin(),
                                       FuncletEnd = MF->begin(),
                                       End = MF->end();
       FuncletStart != End; FuncletStart = FuncletEnd) {
    // Find the end of the funclet
    while (++FuncletEnd != End) {
      if (FuncletEnd->isEHFuncletEntry()) {
        break;
      }
    }

    // Don't emit ip2state entries for cleanup funclets. Any interesting
    // exceptional actions in cleanups must be handled in a separate IR
    // function.
    if (FuncletStart->isCleanupFuncletEntry())
      continue;

    MCSymbol *StartLabel;
    int BaseState;
    if (FuncletStart == MF->begin()) {
      BaseState = NullState;
      StartLabel = Asm->getFunctionBegin();
    } else {
      auto *FuncletPad = cast<FuncletPadInst>(
          FuncletStart->getBasicBlock()->getFirstNonPHIIt());
      assert(FuncInfo.FuncletBaseStateMap.count(FuncletPad) != 0);
      BaseState = FuncInfo.FuncletBaseStateMap.find(FuncletPad)->second;
      StartLabel = getMCSymbolForMBB(Asm, &*FuncletStart);
    }
    assert(StartLabel && "need local function start label");
    IPToStateTable.push_back(
        std::make_pair(create32bitRef(StartLabel), BaseState));

    const MCSymbol *LastChangeLabel = nullptr;
    for (const auto &StateChange : InvokeStateChangeIterator::range(
             FuncInfo, FuncletStart, FuncletEnd, BaseState, &EntryStates,
             &Labeler)) {
      // Compute the label to report as the start of this entry; use the EH
      // start label for the invoke if we have one, otherwise (this is a call
      // which may unwind to our caller and does not have an EH start label, so)
      // use the previous end label.
      const MCSymbol *ChangeLabel = StateChange.NewStartLabel;
      if (!ChangeLabel)
        ChangeLabel = StateChange.PreviousEndLabel;
      // openrt F90: a second change at the same label replaces the first.
      if (ChangeLabel == LastChangeLabel) {
        IPToStateTable.back().second = StateChange.NewState;
        continue;
      }
      LastChangeLabel = ChangeLabel;
      // Emit an entry indicating that PCs after 'Label' have this EH state.
      const MCExpr *LabelExpression = getLabel(ChangeLabel);
      IPToStateTable.push_back(
          std::make_pair(LabelExpression, StateChange.NewState));
      // FIXME: assert that NewState is between CatchLow and CatchHigh.
    }
  }
}

void WinException::emitEHRegistrationOffsetLabel(const WinEHFuncInfo &FuncInfo,
                                                 StringRef FLinkageName) {
  // Outlined helpers called by the EH runtime need to know the offset of the EH
  // registration in order to recover the parent frame pointer. Now that we know
  // we've code generated the parent, we can emit the label assignment that
  // those helpers use to get the offset of the registration node.

  // Compute the parent frame offset. The EHRegNodeFrameIndex will be invalid if
  // after optimization all the invokes were eliminated. We still need to emit
  // the parent frame offset label, but it should be garbage and should never be
  // used.
  int64_t Offset = 0;
  int FI = FuncInfo.EHRegNodeFrameIndex;
  if (FI != INT_MAX) {
    const TargetFrameLowering *TFI = Asm->MF->getSubtarget().getFrameLowering();
    Offset = TFI->getNonLocalFrameIndexReference(*Asm->MF, FI).getFixed();
  }

  MCContext &Ctx = Asm->OutContext;
  MCSymbol *ParentFrameOffset =
      Ctx.getOrCreateParentFrameOffsetSymbol(FLinkageName);
  Asm->OutStreamer->emitAssignment(ParentFrameOffset,
                                   MCConstantExpr::create(Offset, Ctx));
}

/// Emit the language-specific data that _except_handler3 and 4 expect. This is
/// functionally equivalent to the __C_specific_handler table, except it is
/// indexed by state number instead of IP.
void WinException::emitExceptHandlerTable(const MachineFunction *MF) {
  MCStreamer &OS = *Asm->OutStreamer;
  const Function &F = MF->getFunction();
  StringRef FLinkageName = GlobalValue::dropLLVMManglingEscape(F.getName());

  bool VerboseAsm = OS.isVerboseAsm();
  auto AddComment = [&](const Twine &Comment) {
    if (VerboseAsm)
      OS.AddComment(Comment);
  };

  const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();
  emitEHRegistrationOffsetLabel(FuncInfo, FLinkageName);

  // Emit the __ehtable label that we use for llvm.x86.seh.lsda.
  // MSVC's local symbol for the table is __sehtable$ and the function's symbol.
  MCSymbol *LSDALabel = Asm->OutContext.getOrCreateLSDASymbol(FLinkageName);
  OS.emitValueToAlignment(Align(4));
  OS.emitLabel(Asm->OutContext.getOrCreateSymbol(
      Twine("__sehtable$", Asm->getSymbol(&F)->getName())));
  OS.emitLabel(LSDALabel);

  const auto *Per = cast<Function>(F.getPersonalityFn()->stripPointerCasts());
  StringRef PerName = Per->getName();
  int BaseState = -1;
  if (PerName == "_except_handler4") {
    // The LSDA for _except_handler4 starts with this struct, followed by the
    // scope table:
    //
    // struct EH4ScopeTable {
    //   int32_t GSCookieOffset;
    //   int32_t GSCookieXOROffset;
    //   int32_t EHCookieOffset;
    //   int32_t EHCookieXOROffset;
    //   ScopeTableEntry ScopeRecord[];
    // };
    //
    // Offsets are %ebp relative.
    //
    // The GS cookie is present only if the function needs stack protection.
    // GSCookieOffset = -2 means that GS cookie is not used.
    //
    // The EH cookie is always present.
    //
    // Check is done the following way:
    //    (ebp+CookieXOROffset) ^ [ebp+CookieOffset] == _security_cookie

    // openrt I-51 G2: the runtime takes these offsets from the frame pointer
    // it derives from the registration node (the end of the node, where cl
    // keeps %ebp), not from our %ebp: callee-saved pushes and other slots
    // may sit between %ebp and the node. The EH guard holds that frame
    // pointer xor __security_cookie (X86WinEHState); the GS cookie holds
    // %ebp xor __security_cookie, so its XOR offset is %ebp minus that frame
    // pointer.
    const TargetFrameLowering *TFI = MF->getSubtarget().getFrameLowering();
    const MachineFrameInfo &MFI = MF->getFrameInfo();
    Register RegNodeReg;
    int RegNodeEnd = 0;
    if (FuncInfo.EHRegNodeFrameIndex != INT_MAX) {
      int FI = FuncInfo.EHRegNodeFrameIndex;
      RegNodeEnd =
          TFI->getFrameIndexReference(*MF, FI, RegNodeReg).getFixed() +
          MFI.getObjectSize(FI);
    }
    const Register FrameReg =
        MF->getSubtarget().getRegisterInfo()->getFrameRegister(*MF);

    // Retrieve the Guard Stack slot.
    int GSCookieOffset = -2;
    int GSCookieXOROffset = 0;
    if (MFI.hasStackProtectorIndex()) {
      Register Reg;
      int SSPIdx = MFI.getStackProtectorIndex();
      int Off = TFI->getFrameIndexReference(*MF, SSPIdx, Reg).getFixed();
      // Only when both are %ebp-based is the distance a constant.
      if (Reg == RegNodeReg && Reg == FrameReg) {
        GSCookieOffset = Off - RegNodeEnd;
        GSCookieXOROffset = -RegNodeEnd;
      }
    }

    // Retrieve the EH Guard slot.
    // TODO(etienneb): Get rid of this value and change it for and assertion.
    int EHCookieOffset = 9999;
    if (FuncInfo.EHGuardFrameIndex != INT_MAX) {
      Register Reg;
      int EHGuardIdx = FuncInfo.EHGuardFrameIndex;
      EHCookieOffset =
          TFI->getFrameIndexReference(*MF, EHGuardIdx, Reg).getFixed();
      if (Reg == RegNodeReg)
        EHCookieOffset -= RegNodeEnd;
    }

    AddComment("GSCookieOffset");
    OS.emitInt32(GSCookieOffset);
    AddComment("GSCookieXOROffset");
    OS.emitInt32(GSCookieXOROffset);
    AddComment("EHCookieOffset");
    OS.emitInt32(EHCookieOffset);
    AddComment("EHCookieXOROffset");
    OS.emitInt32(0);
    BaseState = -2;
  }

  assert(!FuncInfo.SEHUnwindMap.empty());
  for (const SEHUnwindMapEntry &UME : FuncInfo.SEHUnwindMap) {
    auto *Handler = cast<MachineBasicBlock *>(UME.Handler);
    const MCSymbol *ExceptOrFinally =
        UME.IsFinally ? getMCSymbolForMBB(Asm, Handler) : Handler->getSymbol();
    // -1 is usually the base state for "unwind to caller", but for
    // _except_handler4 it's -2. Do that replacement here if necessary.
    int ToState = UME.ToState == -1 ? BaseState : UME.ToState;
    AddComment("ToState");
    OS.emitInt32(ToState);
    AddComment(UME.IsFinally ? "Null" : "FilterFunction");
    OS.emitValue(create32bitRef(UME.Filter), 4);
    AddComment(UME.IsFinally ? "FinallyFunclet" : "ExceptionHandler");
    OS.emitValue(create32bitRef(ExceptOrFinally), 4);
  }
}

static int getTryRank(const WinEHFuncInfo &FuncInfo, int State) {
  int Rank = 0;
  while (State != -1) {
    ++Rank;
    State = FuncInfo.ClrEHUnwindMap[State].TryParentState;
  }
  return Rank;
}

static int getTryAncestor(const WinEHFuncInfo &FuncInfo, int Left, int Right) {
  int LeftRank = getTryRank(FuncInfo, Left);
  int RightRank = getTryRank(FuncInfo, Right);

  while (LeftRank < RightRank) {
    Right = FuncInfo.ClrEHUnwindMap[Right].TryParentState;
    --RightRank;
  }

  while (RightRank < LeftRank) {
    Left = FuncInfo.ClrEHUnwindMap[Left].TryParentState;
    --LeftRank;
  }

  while (Left != Right) {
    Left = FuncInfo.ClrEHUnwindMap[Left].TryParentState;
    Right = FuncInfo.ClrEHUnwindMap[Right].TryParentState;
  }

  return Left;
}

void WinException::emitCLRExceptionTable(const MachineFunction *MF) {
  // CLR EH "states" are really just IDs that identify handlers/funclets;
  // states, handlers, and funclets all have 1:1 mappings between them, and a
  // handler/funclet's "state" is its index in the ClrEHUnwindMap.
  MCStreamer &OS = *Asm->OutStreamer;
  const WinEHFuncInfo &FuncInfo = *MF->getWinEHFuncInfo();
  MCSymbol *FuncBeginSym = Asm->getFunctionBegin();
  MCSymbol *FuncEndSym = Asm->getFunctionEnd();

  // A ClrClause describes a protected region.
  struct ClrClause {
    const MCSymbol *StartLabel; // Start of protected region
    const MCSymbol *EndLabel;   // End of protected region
    int State;          // Index of handler protecting the protected region
    int EnclosingState; // Index of funclet enclosing the protected region
  };
  SmallVector<ClrClause, 8> Clauses;

  // Build a map from handler MBBs to their corresponding states (i.e. their
  // indices in the ClrEHUnwindMap).
  int NumStates = FuncInfo.ClrEHUnwindMap.size();
  assert(NumStates > 0 && "Don't need exception table!");
  DenseMap<const MachineBasicBlock *, int> HandlerStates;
  for (int State = 0; State < NumStates; ++State) {
    MachineBasicBlock *HandlerBlock =
        cast<MachineBasicBlock *>(FuncInfo.ClrEHUnwindMap[State].Handler);
    HandlerStates[HandlerBlock] = State;
    // Use this loop through all handlers to verify our assumption (used in
    // the MinEnclosingState computation) that enclosing funclets have lower
    // state numbers than their enclosed funclets.
    assert(FuncInfo.ClrEHUnwindMap[State].HandlerParentState < State &&
           "ill-formed state numbering");
  }
  // Map the main function to the NullState.
  HandlerStates[&MF->front()] = NullState;

  // Write out a sentinel indicating the end of the standard (Windows) xdata
  // and the start of the additional (CLR) info.
  OS.emitInt32(0xffffffff);
  // Write out the number of funclets
  OS.emitInt32(NumStates);

  // Walk the machine blocks/instrs, computing and emitting a few things:
  // 1. Emit a list of the offsets to each handler entry, in lexical order.
  // 2. Compute a map (EndSymbolMap) from each funclet to the symbol at its end.
  // 3. Compute the list of ClrClauses, in the required order (inner before
  //    outer, earlier before later; the order by which a forward scan with
  //    early termination will find the innermost enclosing clause covering
  //    a given address).
  // 4. A map (MinClauseMap) from each handler index to the index of the
  //    outermost funclet/function which contains a try clause targeting the
  //    key handler.  This will be used to determine IsDuplicate-ness when
  //    emitting ClrClauses.  The NullState value is used to indicate that the
  //    top-level function contains a try clause targeting the key handler.
  // HandlerStack is a stack of (PendingStartLabel, PendingState) pairs for
  // try regions we entered before entering the PendingState try but which
  // we haven't yet exited.
  SmallVector<std::pair<const MCSymbol *, int>, 4> HandlerStack;
  // EndSymbolMap and MinClauseMap are maps described above.
  std::unique_ptr<MCSymbol *[]> EndSymbolMap(new MCSymbol *[NumStates]);
  SmallVector<int, 4> MinClauseMap((size_t)NumStates, NumStates);

  // Visit the root function and each funclet.
  for (MachineFunction::const_iterator FuncletStart = MF->begin(),
                                       FuncletEnd = MF->begin(),
                                       End = MF->end();
       FuncletStart != End; FuncletStart = FuncletEnd) {
    int FuncletState = HandlerStates[&*FuncletStart];
    // Find the end of the funclet
    MCSymbol *EndSymbol = FuncEndSym;
    while (++FuncletEnd != End) {
      if (FuncletEnd->isEHFuncletEntry()) {
        EndSymbol = getMCSymbolForMBB(Asm, &*FuncletEnd);
        break;
      }
    }
    // Emit the function/funclet end and, if this is a funclet (and not the
    // root function), record it in the EndSymbolMap.
    OS.emitValue(getOffset(EndSymbol, FuncBeginSym), 4);
    if (FuncletState != NullState) {
      // Record the end of the handler.
      EndSymbolMap[FuncletState] = EndSymbol;
    }

    // Walk the state changes in this function/funclet and compute its clauses.
    // Funclets always start in the null state.
    const MCSymbol *CurrentStartLabel = nullptr;
    int CurrentState = NullState;
    assert(HandlerStack.empty());
    for (const auto &StateChange :
         InvokeStateChangeIterator::range(FuncInfo, FuncletStart, FuncletEnd)) {
      // Close any try regions we're not still under
      int StillPendingState =
          getTryAncestor(FuncInfo, CurrentState, StateChange.NewState);
      while (CurrentState != StillPendingState) {
        assert(CurrentState != NullState &&
               "Failed to find still-pending state!");
        // Close the pending clause
        Clauses.push_back({CurrentStartLabel, StateChange.PreviousEndLabel,
                           CurrentState, FuncletState});
        // Now the next-outer try region is current
        CurrentState = FuncInfo.ClrEHUnwindMap[CurrentState].TryParentState;
        // Pop the new start label from the handler stack if we've exited all
        // inner try regions of the corresponding try region.
        if (HandlerStack.back().second == CurrentState)
          CurrentStartLabel = HandlerStack.pop_back_val().first;
      }

      if (StateChange.NewState != CurrentState) {
        // For each clause we're starting, update the MinClauseMap so we can
        // know which is the topmost funclet containing a clause targeting
        // it.
        for (int EnteredState = StateChange.NewState;
             EnteredState != CurrentState;
             EnteredState =
                 FuncInfo.ClrEHUnwindMap[EnteredState].TryParentState) {
          int &MinEnclosingState = MinClauseMap[EnteredState];
          if (FuncletState < MinEnclosingState)
            MinEnclosingState = FuncletState;
        }
        // Save the previous current start/label on the stack and update to
        // the newly-current start/state.
        HandlerStack.emplace_back(CurrentStartLabel, CurrentState);
        CurrentStartLabel = StateChange.NewStartLabel;
        CurrentState = StateChange.NewState;
      }
    }
    assert(HandlerStack.empty());
  }

  // Now emit the clause info, starting with the number of clauses.
  OS.emitInt32(Clauses.size());
  for (ClrClause &Clause : Clauses) {
    // Emit a CORINFO_EH_CLAUSE :
    /*
      struct CORINFO_EH_CLAUSE
      {
          CORINFO_EH_CLAUSE_FLAGS Flags;         // actually a CorExceptionFlag
          DWORD                   TryOffset;
          DWORD                   TryLength;     // actually TryEndOffset
          DWORD                   HandlerOffset;
          DWORD                   HandlerLength; // actually HandlerEndOffset
          union
          {
              DWORD               ClassToken;   // use for catch clauses
              DWORD               FilterOffset; // use for filter clauses
          };
      };

      enum CORINFO_EH_CLAUSE_FLAGS
      {
          CORINFO_EH_CLAUSE_NONE    = 0,
          CORINFO_EH_CLAUSE_FILTER  = 0x0001, // This clause is for a filter
          CORINFO_EH_CLAUSE_FINALLY = 0x0002, // This clause is a finally clause
          CORINFO_EH_CLAUSE_FAULT   = 0x0004, // This clause is a fault clause
      };
      typedef enum CorExceptionFlag
      {
          COR_ILEXCEPTION_CLAUSE_NONE,
          COR_ILEXCEPTION_CLAUSE_FILTER  = 0x0001, // This is a filter clause
          COR_ILEXCEPTION_CLAUSE_FINALLY = 0x0002, // This is a finally clause
          COR_ILEXCEPTION_CLAUSE_FAULT = 0x0004,   // This is a fault clause
          COR_ILEXCEPTION_CLAUSE_DUPLICATED = 0x0008, // duplicated clause. This
                                                      // clause was duplicated
                                                      // to a funclet which was
                                                      // pulled out of line
      } CorExceptionFlag;
    */
    // Add 1 to the start/end of the EH clause; the IP associated with a
    // call when the runtime does its scan is the IP of the next instruction
    // (the one to which control will return after the call), so we need
    // to add 1 to the end of the clause to cover that offset.  We also add
    // 1 to the start of the clause to make sure that the ranges reported
    // for all clauses are disjoint.  Note that we'll need some additional
    // logic when machine traps are supported, since in that case the IP
    // that the runtime uses is the offset of the faulting instruction
    // itself; if such an instruction immediately follows a call but the
    // two belong to different clauses, we'll need to insert a nop between
    // them so the runtime can distinguish the point to which the call will
    // return from the point at which the fault occurs.

    const MCExpr *ClauseBegin =
        getOffsetPlusOne(Clause.StartLabel, FuncBeginSym);
    const MCExpr *ClauseEnd = getOffsetPlusOne(Clause.EndLabel, FuncBeginSym);

    const ClrEHUnwindMapEntry &Entry = FuncInfo.ClrEHUnwindMap[Clause.State];
    MachineBasicBlock *HandlerBlock = cast<MachineBasicBlock *>(Entry.Handler);
    MCSymbol *BeginSym = getMCSymbolForMBB(Asm, HandlerBlock);
    const MCExpr *HandlerBegin = getOffset(BeginSym, FuncBeginSym);
    MCSymbol *EndSym = EndSymbolMap[Clause.State];
    const MCExpr *HandlerEnd = getOffset(EndSym, FuncBeginSym);

    uint32_t Flags = 0;
    switch (Entry.HandlerType) {
    case ClrHandlerType::Catch:
      // Leaving bits 0-2 clear indicates catch.
      break;
    case ClrHandlerType::Filter:
      Flags |= 1;
      break;
    case ClrHandlerType::Finally:
      Flags |= 2;
      break;
    case ClrHandlerType::Fault:
      Flags |= 4;
      break;
    }
    if (Clause.EnclosingState != MinClauseMap[Clause.State]) {
      // This is a "duplicate" clause; the handler needs to be entered from a
      // frame above the one holding the invoke.
      assert(Clause.EnclosingState > MinClauseMap[Clause.State]);
      Flags |= 8;
    }
    OS.emitInt32(Flags);

    // Write the clause start/end
    OS.emitValue(ClauseBegin, 4);
    OS.emitValue(ClauseEnd, 4);

    // Write out the handler start/end
    OS.emitValue(HandlerBegin, 4);
    OS.emitValue(HandlerEnd, 4);

    // Write out the type token or filter offset
    assert(Entry.HandlerType != ClrHandlerType::Filter && "NYI: filters");
    OS.emitInt32(Entry.TypeToken);
  }
}
