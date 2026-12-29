//===-- sanitizer_win_cl_cov_8bit.cpp -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: inline 8-bit counters of cl objects (layout:
// sanitizer_win_cl_coverage.h).
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
extern "C" void __sanitizer_cov_8bit_counters_init(uint8_t *start,
                                                   uint8_t *stop);
extern "C" void __sanitizer_cov_8bit_counters_cleanup(uint8_t *start,
                                                      uint8_t *stop);
static uint8_t *b, *e;
static void __cdecl Cleanup8bitCounters() {
  __sanitizer_cov_8bit_counters_cleanup(b, e);
}
static void Register8bitCounters() {
  if (__sancov_cl::Range(__sancov$8bitCountersStart, __sancov$8bitCountersEnd,
                         1, &b, &e)) {
    __sanitizer_cov_8bit_counters_init(b, e);
    atexit(Cleanup8bitCounters);
  }
}
SANCOV_CL_INITIALIZER(_Sancov8bitUsed, Register8bitCounters)
#endif  // SANITIZER_WINDOWS
