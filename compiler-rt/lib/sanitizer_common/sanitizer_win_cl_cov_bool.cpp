//===-- sanitizer_win_cl_cov_bool.cpp -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: inline bool flags of cl objects (layout:
// sanitizer_win_cl_coverage.h).
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
extern "C" void __sanitizer_cov_bool_flag_init(bool *start, bool *stop);
static void RegisterBoolFlags() {
  uint8_t *b, *e;
  if (__sancov_cl::Range(__sancov$BoolFlagStart, __sancov$BoolFlagEnd, 1, &b,
                         &e))
    __sanitizer_cov_bool_flag_init((bool *)b, (bool *)e);
}
SANCOV_CL_INITIALIZER(_SancovBoolFlagUsed, RegisterBoolFlags)
#endif  // SANITIZER_WINDOWS
