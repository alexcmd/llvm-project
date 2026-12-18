//===-- sanitizer_win_cl_cov_indirect.cpp ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: the indirect-call hook of cl objects (layout:
// sanitizer_win_cl_coverage.h).
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
// cl's indirect-calls instrumentation calls __sanitizer_cov_trace_pc_indirect
// with the callee in the first argument register (observed); the runtimes
// define it as __sanitizer_cov_trace_pc_indir. A tail call keeps the caller's
// return address, which the hook records as the call site.
extern "C" void __sanitizer_cov_trace_pc_indir(uintptr_t callee);
extern "C" void __sanitizer_cov_trace_pc_indirect(uintptr_t callee) {
#if defined(__clang__)
  [[clang::musttail]] return __sanitizer_cov_trace_pc_indir(callee);
#else
  __sanitizer_cov_trace_pc_indir(callee);
#endif
}
#endif  // SANITIZER_WINDOWS
