//===- llvm/CodeGen/WinEHFuncInfo.h -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Data structures and associated state for Windows exception handling schemes.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CODEGEN_WINEHFUNCINFO_H
#define LLVM_CODEGEN_WINEHFUNCINFO_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/PointerUnion.h"
#include "llvm/ADT/SmallVector.h"
#include <cstdint>
#include <limits>
#include <utility>

namespace llvm {

class AllocaInst;
class BasicBlock;
class FuncletPadInst;
class Function;
class GlobalVariable;
class Instruction;
class InvokeInst;
class MachineBasicBlock;
class MachineInstr;
class MCSymbol;

// The following structs respresent the .xdata tables for various
// Windows-related EH personalities.

using MBBOrBasicBlock = PointerUnion<const BasicBlock *, MachineBasicBlock *>;

struct CxxUnwindMapEntry {
  enum class ActionType : uint8_t {
    NoUW,
    DtorWithObj,
    DtorWithPtrToObj,
    Cleanup,
  } Type = ActionType::NoUW;

  int ToState;
  MBBOrBasicBlock Cleanup;
  /// The catch funclet which owns this state, or null for the parent function.
  MBBOrBasicBlock Owner;

  /// Direct destructor action and its parent-frame object slot. These compact
  /// forms coexist with Cleanup so FrameHandler3 can continue using the
  /// outlined funclet. With Type == Cleanup, a non-null Action is a direct
  /// RVA action without an object (FH4 terminate state: __std_terminate).
  const Function *Action = nullptr;
  union {
    const AllocaInst *Alloca;
    int FrameIndex;
  } Object = {};
};

struct CxxUnwindMapEntry4Override {
  int State;
  CxxUnwindMapEntry Entry;
};

/// Similar to CxxUnwindMapEntry, but supports SEH filters.
struct SEHUnwindMapEntry {
  /// If unwinding continues through this handler, transition to the handler at
  /// this state. This indexes into SEHUnwindMap.
  int ToState = -1;

  bool IsFinally = false;

  /// Holds the filter expression function.
  const Function *Filter = nullptr;

  /// Holds the __except or __finally basic block.
  MBBOrBasicBlock Handler;
};

struct WinEHHandlerType {
  int Adjectives;
  /// The CatchObj starts out life as an LLVM alloca and is eventually turned
  /// frame index.
  union {
    const AllocaInst *Alloca;
    int FrameIndex;
  } CatchObj = {};
  GlobalVariable *TypeDescriptor;
  MBBOrBasicBlock Handler;
  /// FrameHandler4 continuation targets. Records with at most two targets use
  /// their indices; larger records retain the address-return convention.
  SmallVector<MBBOrBasicBlock, 2> Continuations;
};

struct WinEHTryBlockMapEntry {
  int TryLow = -1;
  int TryHigh = -1;
  int CatchHigh = -1;
  /// The catch funclet which owns this try, or null for the parent function.
  MBBOrBasicBlock Owner;
  SmallVector<WinEHHandlerType, 1> HandlerArray;
};

enum class ClrHandlerType { Catch, Finally, Fault, Filter };

struct ClrEHUnwindMapEntry {
  MBBOrBasicBlock Handler;
  uint32_t TypeToken;
  int HandlerParentState; ///< Outer handler enclosing this entry's handler
  int TryParentState; ///< Outer try region enclosing this entry's try region,
                      ///< treating later catches on same try as "outer"
  ClrHandlerType HandlerType;
};

/// x64 table SEH: a call to _local_unwind that runs one __finally (its cleanup
/// funclet) for an abnormal exit of the __try (cl: return/break/goto). Its
/// scope-table entry covers [Begin, End); End is the resume target, so the
/// runtime runs the handler and continues there.
struct SEHLocalUnwindSite {
  MCSymbol *Begin = nullptr;
  MCSymbol *End = nullptr;
  const MachineBasicBlock *Funclet = nullptr;
};

struct WinEHFuncInfo {
  DenseMap<const Instruction *, int> EHPadStateMap;
  DenseMap<const FuncletPadInst *, int> FuncletBaseStateMap;
  DenseMap<const InvokeInst *, int> InvokeStateMap;
  DenseMap<MCSymbol *, std::pair<int, MCSymbol *>> LabelToStateMap;
  DenseMap<const BasicBlock *, int> BlockToStateMap; // for AsynchEH
  /// EH scope containing each machine block, captured after CFG transforms for
  /// FrameHandler4 catchret continuation-index lowering.
  DenseMap<const MachineBasicBlock *, int> EHScopeMembership;
  SmallVector<CxxUnwindMapEntry, 4> CxxUnwindMap;
  /// FuncInfo4 can give a catch record a different action at a state also
  /// present in its parent record, avoiding a duplicate catch-base state.
  SmallVector<CxxUnwindMapEntry4Override, 2> CxxUnwindMap4Overrides;
  SmallVector<WinEHTryBlockMapEntry, 4> TryBlockMap;
  SmallVector<SEHUnwindMapEntry, 4> SEHUnwindMap;
  SmallVector<ClrEHUnwindMapEntry, 4> ClrEHUnwindMap;
  SmallVector<SEHLocalUnwindSite, 1> SEHLocalUnwindSites;
  /// openrt F100: x64 ip2state labels at nounwind calls (pre-instruction,
  /// post-instruction symbol; either may be null). An ip2state entry can start
  /// only at a label, and nounwind calls had none: a state change at such a
  /// call was placed at the end label of the invoke laid out before it and
  /// also covered the nounwind calls in between. WinException plans the
  /// labels in beginFunction (final layout) and sets them as instruction
  /// symbols; the target emits a nop where a return address would otherwise
  /// sit on such a label.
  DenseMap<const MachineInstr *, std::pair<MCSymbol *, MCSymbol *>>
      NoUnwindCallLabels;
  int UnwindHelpFrameIdx = std::numeric_limits<int>::max();
  int PSPSymFrameIdx = std::numeric_limits<int>::max();

  int getLastStateNumber() const { return CxxUnwindMap.size() - 1; }

  LLVM_ABI void addIPToStateRange(const InvokeInst *II, MCSymbol *InvokeBegin,
                                  MCSymbol *InvokeEnd);

  LLVM_ABI void addIPToStateRange(int State, MCSymbol *InvokeBegin,
                                  MCSymbol *InvokeEnd);

  int EHRegNodeFrameIndex = std::numeric_limits<int>::max();
  int EHRegNodeEndOffset = std::numeric_limits<int>::max();
  int EHGuardFrameIndex = std::numeric_limits<int>::max();
  int SEHSetFrameOffset = std::numeric_limits<int>::max();

  LLVM_ABI WinEHFuncInfo();
};

/// Analyze the IR in ParentFn and its handlers to build WinEHFuncInfo, which
/// describes the state numbers and tables used by the MSVC C++ personality
/// routines. This analysis assumes that WinEHPrepare has already been run.
LLVM_ABI void calculateWinCXXEHStateNumbers(const Function *ParentFn,
                                            WinEHFuncInfo &FuncInfo);

LLVM_ABI void calculateSEHStateNumbers(const Function *ParentFn,
                                       WinEHFuncInfo &FuncInfo);

LLVM_ABI void calculateClrEHStateNumbers(const Function *Fn,
                                         WinEHFuncInfo &FuncInfo);

// For AsynchEH (VC++ option -EHa)
LLVM_ABI void calculateCXXStateForAsynchEH(const BasicBlock *BB, int State,
                                           WinEHFuncInfo &FuncInfo);
LLVM_ABI void calculateSEHStateForAsynchEH(const BasicBlock *BB, int State,
                                           WinEHFuncInfo &FuncInfo);

/// openrt F90/F91: the C++ EH state that reaches a point along the IR control
/// flow (the rule of WinException's computeBlockEntryStates for the ip2state
/// table). The entry block and EH pads start at WinEHUnknownFlowState (the
/// base state of their funclet), an invoke's normal edge carries the invoke's
/// state, a call that may throw resets to the base state, a catchret edge
/// brings the state around the try, and two states meet in their nearest
/// common ancestor on the unwind chain (a base state meets anything to the
/// base state). openrt F99: a merge keeps a deeper state that one path brings
/// when the end of its scope (the nounwind call of its cleanup's destructor)
/// is still ahead on every path from the merge. Needs
/// calculateWinCXXEHStateNumbers. Unreachable blocks get
/// WinEHUnknownFlowState.
constexpr int WinEHUnknownFlowState = std::numeric_limits<int>::min();
LLVM_ABI void
calculateWinCXXFlowStates(const Function &F, const WinEHFuncInfo &FuncInfo,
                          DenseMap<const BasicBlock *, int> &EntryStates);
/// The flow state right before \p I (from the map above).
LLVM_ABI int
getWinCXXFlowState(const Instruction &I, const WinEHFuncInfo &FuncInfo,
                   const DenseMap<const BasicBlock *, int> &EntryStates);
/// The first function the cleanup of \p State calls (the destructor of the
/// object whose scope the state is), or null. On the normal path a nounwind
/// call of it ends that scope: the flow state becomes the state's ToState.
LLVM_ABI const Function *getWinCXXCleanupCallee(const WinEHFuncInfo &FuncInfo,
                                                int State);

} // end namespace llvm

#endif // LLVM_CODEGEN_WINEHFUNCINFO_H
