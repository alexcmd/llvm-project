//===-- sanitizer_win_cl_cov_bool.cpp -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: inline bool flags of cl objects (layout:
// sanitizer_win_cl_coverage.h). cl's libraries register them as 8-bit counters
// (observed); libFuzzer has no __sanitizer_cov_bool_flag_init.
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
extern "C" void __sanitizer_cov_8bit_counters_init(uint8_t *start,
                                                   uint8_t *stop);
extern "C" void __sanitizer_cov_8bit_counters_cleanup(uint8_t *start,
                                                      uint8_t *stop);
static uint8_t *b, *e;
static void __cdecl CleanupBoolFlags() {
  __sanitizer_cov_8bit_counters_cleanup(b, e);
}
static void RegisterBoolFlags() {
  if (__sancov_cl::Range(__sancov$BoolFlagStart, __sancov$BoolFlagEnd, 1, &b,
                         &e)) {
    __sanitizer_cov_8bit_counters_init(b, e);
    atexit(CleanupBoolFlags);
  }
}
SANCOV_CL_INITIALIZER(_SancovBoolFlagUsed, RegisterBoolFlags)
#endif  // SANITIZER_WINDOWS
