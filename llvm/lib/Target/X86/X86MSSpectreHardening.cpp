//===-- X86MSSpectreHardening.cpp - cl /Qspectre-load[-cf] for x86 --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// CL-SPECTRE: the code of cl's /Qspectre-load and /Qspectre-load-cf (clang
/// sets the function attribute "ms-spectre-load" to "all" or "cf"; a function
/// with __declspec(spectre(nomitigation)) has none). What cl 14.51 emits
/// (observed, x64 and x86, /Od /O1 /O2):
///
///  * "all": an LFENCE after every instruction that reads memory, the pops
///    of the epilogue included.
///  * both: `ret` becomes `pop r11; lfence; jmp r11` (x64, REX.W jmp) or
///    `pop ecx; lfence; [add esp, n;] jmp ecx` (x86); an indirect call
///    through memory becomes `mov r, [m]; lfence; call r` (r11 on x64, a free
///    register on x86); an indirect jump through memory (jump table, tail
///    call) is preceded by `xor r, [m]` twice (r keeps its value) and an
///    LFENCE; one through a register that a load of the same block set gets
///    an LFENCE after that load.
///
/// The LFENCEs after loads are placed after register allocation and frame
/// lowering, as late as the LVI passes, so that nothing moves loads across
/// them.
///
//===----------------------------------------------------------------------===//

#include "X86.h"
#include "X86InstrBuilder.h"
#include "X86InstrInfo.h"
#include "X86Subtarget.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineBasicBlock.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/IR/Function.h"

using namespace llvm;

#define DEBUG_TYPE "x86-ms-spectre"

STATISTIC(NumLoadFences, "Number of LFENCEs inserted after loads");
STATISTIC(NumRets, "Number of returns hardened");
STATISTIC(NumIndirect, "Number of indirect branches hardened");

namespace {

class X86MSSpectreHardeningLegacy : public MachineFunctionPass {
public:
  static char ID;
  X86MSSpectreHardeningLegacy() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override {
    return "X86 Microsoft Spectre load hardening";
  }
  bool runOnMachineFunction(MachineFunction &MF) override;
};

} // end anonymous namespace

char X86MSSpectreHardeningLegacy::ID = 0;

static bool isReturn(unsigned Opc) {
  return Opc == X86::RET64 || Opc == X86::RET32 || Opc == X86::RETI64 ||
         Opc == X86::RETI32;
}

static bool isMemoryCall(unsigned Opc) {
  switch (Opc) {
  case X86::CALL64m:
  case X86::CALL32m:
  case X86::CALL64m_NT:
  case X86::CALL32m_NT:
    return true;
  default:
    return false;
  }
}

static bool isMemoryBranch(unsigned Opc) {
  switch (Opc) {
  case X86::JMP64m:
  case X86::JMP32m:
  case X86::JMP64m_REX:
  case X86::JMP64m_NT:
  case X86::JMP32m_NT:
  case X86::TAILJMPm64:
  case X86::TAILJMPm64_REX:
  case X86::TAILJMPm:
    return true;
  default:
    return false;
  }
}

static bool isRegisterBranch(unsigned Opc) {
  switch (Opc) {
  case X86::CALL64r:
  case X86::CALL32r:
  case X86::CALL64r_NT:
  case X86::CALL32r_NT:
  case X86::JMP64r:
  case X86::JMP32r:
  case X86::JMP64r_REX:
  case X86::JMP64r_NT:
  case X86::JMP32r_NT:
  case X86::TAILJMPr64:
  case X86::TAILJMPr64_REX:
  case X86::TAILJMPr:
    return true;
  default:
    return false;
  }
}

/// An instruction after which "all" puts an LFENCE.
static bool readsMemory(const MachineInstr &MI) {
  if (!MI.mayLoad() || MI.isPseudo() || MI.isMetaInstruction() ||
      MI.isInlineAsm() || MI.isCall() || MI.isReturn() || MI.isBranch() ||
      MI.isBundled())
    return false;
  switch (MI.getOpcode()) {
  case X86::LFENCE:
  case X86::MFENCE:
  case X86::SFENCE:
    return false;
  default:
    return true;
  }
}

static MachineInstr *insertLFenceAfter(MachineInstr &MI,
                                       const X86InstrInfo *TII) {
  MachineBasicBlock &MBB = *MI.getParent();
  return BuildMI(MBB, std::next(MI.getIterator()), MI.getDebugLoc(),
                 TII->get(X86::LFENCE));
}

static bool hardenReturn(MachineInstr &MI, const X86Subtarget &ST) {
  const X86InstrInfo *TII = ST.getInstrInfo();
  const X86RegisterInfo *TRI = ST.getRegisterInfo();
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  bool Is64 = ST.is64Bit();
  static const MCPhysReg Scratch64[] = {X86::R11, X86::R10};
  static const MCPhysReg Scratch32[] = {X86::ECX, X86::EDX};
  Register Scratch;
  for (MCPhysReg R :
       Is64 ? ArrayRef<MCPhysReg>(Scratch64) : ArrayRef<MCPhysReg>(Scratch32)) {
    if (!MI.readsRegister(R, TRI)) {
      Scratch = R;
      break;
    }
  }
  if (!Scratch.isValid())
    return false;
  int64_t Pop = 0;
  if (MI.getOpcode() == X86::RETI32 || MI.getOpcode() == X86::RETI64)
    Pop = MI.getOperand(0).getImm();

  BuildMI(MBB, MI, DL, TII->get(Is64 ? X86::POP64r : X86::POP32r))
      .addReg(Scratch, RegState::Define)
      .setMIFlag(MachineInstr::FrameDestroy);
  BuildMI(MBB, MI, DL, TII->get(X86::LFENCE));
  if (Pop) {
    Register SP = Is64 ? X86::RSP : X86::ESP;
    BuildMI(MBB, MI, DL, TII->get(Is64 ? X86::ADD64ri32 : X86::ADD32ri), SP)
        .addReg(SP)
        .addImm(Pop)
        .setMIFlag(MachineInstr::FrameDestroy)
        ->addRegisterDead(X86::EFLAGS, TRI);
  }
  // The FrameDestroy flag tells the asm printer that this jump is a return
  // (no int3 after it for /Qspectre-jmp, as cl).
  MachineInstrBuilder Jmp =
      BuildMI(MBB, MI, DL, TII->get(Is64 ? X86::JMP64r_REX : X86::JMP32r))
          .addReg(Scratch, RegState::Kill)
          .setMIFlag(MachineInstr::FrameDestroy);
  // Keep the return value registers alive up to the jump.
  for (const MachineOperand &MO : MI.implicit_operands())
    if (MO.isReg() && MO.isUse())
      Jmp.addReg(MO.getReg(), RegState::Implicit);
  MI.eraseFromParent();
  ++NumRets;
  return true;
}

static void hardenMemoryBranch(MachineInstr &MI, const X86Subtarget &ST) {
  const X86InstrInfo *TII = ST.getInstrInfo();
  const X86RegisterInfo *TRI = ST.getRegisterInfo();
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  bool Is64 = ST.is64Bit();
  Register Base = MI.getOperand(X86::AddrBaseReg).getReg();
  Register Index = MI.getOperand(X86::AddrIndexReg).getReg();
  auto InAddress = [&](MCPhysReg R) {
    return (Base.isPhysical() && TRI->regsOverlap(Base, R)) ||
           (Index.isPhysical() && TRI->regsOverlap(Index, R));
  };
  // xor r, [m] twice leaves r as it was, so any register serves.
  static const MCPhysReg Xor64[] = {X86::R11, X86::R10, X86::RAX};
  static const MCPhysReg Xor32[] = {X86::EAX, X86::ECX, X86::EDX};
  Register R;
  for (MCPhysReg C :
       Is64 ? ArrayRef<MCPhysReg>(Xor64) : ArrayRef<MCPhysReg>(Xor32)) {
    if (!InAddress(C)) {
      R = C;
      break;
    }
  }
  for (int K = 0; K != 2; ++K) {
    MachineInstrBuilder B =
        BuildMI(MBB, MI, DL, TII->get(Is64 ? X86::XOR64rm : X86::XOR32rm), R)
            .addReg(R, K == 0 ? RegState::Undef : RegState{});
    for (unsigned Op = 0; Op != X86::AddrNumOperands; ++Op)
      B.add(MI.getOperand(Op));
    for (MachineOperand &MO : B->operands())
      if (MO.isReg() && MO.isUse())
        MO.setIsKill(false);
    B->addRegisterDead(X86::EFLAGS, TRI);
  }
  BuildMI(MBB, MI, DL, TII->get(X86::LFENCE));
  ++NumIndirect;
}

/// A call through memory: `mov r, [m]; lfence; call r` (cl 14.51).
static bool hardenMemoryCall(MachineInstr &MI, const X86Subtarget &ST) {
  const X86InstrInfo *TII = ST.getInstrInfo();
  const X86RegisterInfo *TRI = ST.getRegisterInfo();
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  DebugLoc DL = MI.getDebugLoc();
  bool Is64 = ST.is64Bit();
  static const MCPhysReg Regs64[] = {X86::R11, X86::R10};
  static const MCPhysReg Regs32[] = {X86::EAX, X86::ECX, X86::EDX};
  Register R;
  for (MCPhysReg C :
       Is64 ? ArrayRef<MCPhysReg>(Regs64) : ArrayRef<MCPhysReg>(Regs32)) {
    if (!MI.readsRegister(C, TRI)) {
      R = C;
      break;
    }
  }
  if (!R.isValid())
    return false;
  MachineInstrBuilder Load =
      BuildMI(MBB, MI, DL, TII->get(Is64 ? X86::MOV64rm : X86::MOV32rm), R);
  for (unsigned Op = 0; Op != X86::AddrNumOperands; ++Op)
    Load.add(MI.getOperand(Op));
  Load.setMemRefs(MI.memoperands());
  BuildMI(MBB, MI, DL, TII->get(X86::LFENCE));
  unsigned Opc = MI.getOpcode();
  unsigned NewOpc = Opc == X86::CALL64m      ? X86::CALL64r
                    : Opc == X86::CALL64m_NT ? X86::CALL64r_NT
                    : Opc == X86::CALL32m_NT ? X86::CALL32r_NT
                                             : X86::CALL32r;
  MachineInstrBuilder Call =
      BuildMI(MBB, MI, DL, TII->get(NewOpc)).addReg(R, RegState::Kill);
  // The register mask and the implicit operands of the call.
  for (unsigned Op = X86::AddrNumOperands, E = MI.getNumOperands(); Op != E;
       ++Op)
    Call.add(MI.getOperand(Op));
  Call->setFlags(MI.getFlags());
  if (MI.shouldUpdateAdditionalCallInfo())
    MF.moveAdditionalCallInfo(&MI, Call.getInstr());
  MI.eraseFromParent();
  ++NumIndirect;
  return true;
}

/// An indirect branch through \p MI's register: an LFENCE after the load of
/// the same block that set it.
static bool hardenRegisterBranch(MachineInstr &MI, const X86Subtarget &ST) {
  const X86RegisterInfo *TRI = ST.getRegisterInfo();
  Register Target = MI.getOperand(0).getReg();
  if (!Target.isPhysical())
    return false;
  MachineBasicBlock &MBB = *MI.getParent();
  for (auto I = std::next(MI.getReverseIterator()), E = MBB.instr_rend(); I != E;
       ++I) {
    if (I->isDebugInstr() || I->isMetaInstruction())
      continue;
    if (!I->modifiesRegister(Target, TRI))
      continue;
    if (!readsMemory(*I))
      return false;
    insertLFenceAfter(*I, ST.getInstrInfo());
    ++NumIndirect;
    return true;
  }
  return false;
}

static bool runX86MSSpectreHardening(MachineFunction &MF) {
  const Function &F = MF.getFunction();
  Attribute A = F.getFnAttribute("ms-spectre-load");
  if (!A.isValid())
    return false;
  bool All = A.getValueAsString() == "all";
  const X86Subtarget &ST = MF.getSubtarget<X86Subtarget>();
  const X86InstrInfo *TII = ST.getInstrInfo();

  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    SmallVector<MachineInstr *, 32> Work;
    for (MachineInstr &MI : MBB)
      Work.push_back(&MI);
    for (MachineInstr *MI : Work) {
      unsigned Opc = MI->getOpcode();
      if (isReturn(Opc)) {
        Changed |= hardenReturn(*MI, ST);
        continue;
      }
      if (isMemoryCall(Opc)) {
        if (hardenMemoryCall(*MI, ST)) {
          Changed = true;
          continue;
        }
        hardenMemoryBranch(*MI, ST);
        Changed = true;
        continue;
      }
      if (isMemoryBranch(Opc)) {
        hardenMemoryBranch(*MI, ST);
        Changed = true;
        continue;
      }
      if (isRegisterBranch(Opc)) {
        // With "all" the load has its LFENCE already.
        if (!All)
          Changed |= hardenRegisterBranch(*MI, ST);
        continue;
      }
      if (All && readsMemory(*MI)) {
        insertLFenceAfter(*MI, TII);
        ++NumLoadFences;
        Changed = true;
      }
    }
  }
  return Changed;
}

bool X86MSSpectreHardeningLegacy::runOnMachineFunction(MachineFunction &MF) {
  return runX86MSSpectreHardening(MF);
}

INITIALIZE_PASS(X86MSSpectreHardeningLegacy, DEBUG_TYPE,
                "X86 Microsoft Spectre load hardening", false, false)

FunctionPass *llvm::createX86MSSpectreHardeningLegacyPass() {
  return new X86MSSpectreHardeningLegacy();
}
