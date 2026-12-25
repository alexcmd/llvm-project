//===-- sanitizer_win_cl_cov_guard.cpp ------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: trace-pc-guard guards of cl objects (layout:
// sanitizer_win_cl_coverage.h).
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
extern "C" void __sanitizer_cov_trace_pc_guard_init(uint32_t *start,
                                                    uint32_t *stop);
extern "C" void __sanitizer_cov_trace_pc_guard_cleanup(uint32_t *start,
                                                       uint32_t *stop);
static uint8_t *b, *e;
static void __cdecl CleanupGuards() {
  __sanitizer_cov_trace_pc_guard_cleanup((uint32_t *)b, (uint32_t *)e);
}
static void RegisterGuards() {
  if (__sancov_cl::Range(__sancov$TracePCGuardStart, __sancov$TracePCGuardEnd,
                         sizeof(uint32_t), &b, &e)) {
    __sanitizer_cov_trace_pc_guard_init((uint32_t *)b, (uint32_t *)e);
    atexit(CleanupGuards);
  }
}
SANCOV_CL_INITIALIZER(_SancovPcGuardUsed, RegisterGuards)
#endif  // SANITIZER_WINDOWS
