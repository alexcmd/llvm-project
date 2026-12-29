//===- MSVCRuntimeChecks.h - Run-time checks of cl /RTC ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Inserts the checks of cl /RTCs and /RTCu into the functions that clang marked
// with the attribute "msvc-rtc" (clang/lib/CodeGen/CGMSRuntimeChecks.cpp), and
// the hooks that let the CRT initialize its side of them.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TRANSFORMS_INSTRUMENTATION_MSVCRUNTIMECHECKS_H
#define LLVM_TRANSFORMS_INSTRUMENTATION_MSVCRUNTIMECHECKS_H

#include "llvm/IR/PassManager.h"

namespace llvm {

class Module;

class MSVCRuntimeChecksPass
    : public RequiredPassInfoMixin<MSVCRuntimeChecksPass> {
public:
  LLVM_ABI PreservedAnalyses run(Module &M, ModuleAnalysisManager &MAM);
};

} // namespace llvm

#endif // LLVM_TRANSFORMS_INSTRUMENTATION_MSVCRUNTIMECHECKS_H
