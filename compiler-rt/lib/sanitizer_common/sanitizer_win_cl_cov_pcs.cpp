//===-- sanitizer_win_cl_cov_pcs.cpp --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: PC tables of cl objects (layout:
// sanitizer_win_cl_coverage.h).
//
//===----------------------------------------------------------------------===//
#include "sanitizer_win_cl_coverage.h"
#if SANITIZER_WINDOWS
extern "C" void __sanitizer_cov_pcs_init(const uintptr_t *pcs_beg,
                                         const uintptr_t *pcs_end);
extern "C" void __sanitizer_cov_pcs_cleanup(const uintptr_t *pcs_beg,
                                            const uintptr_t *pcs_end);
static const uintptr_t *b, *e;
static void __cdecl CleanupPCTable() { __sanitizer_cov_pcs_cleanup(b, e); }
static void RegisterPCTable() {
  if (size_t n = __sancov_cl::PCTableEntries()) {
    b = (const uintptr_t *)(__sancov$PCTableStart + SANCOV_CL_MARKER_BYTES);
    e = b + 2 * n;
    __sanitizer_cov_pcs_init(b, e);
    atexit(CleanupPCTable);
  }
}
SANCOV_CL_INITIALIZER(_SancovPcTableUsed, RegisterPCTable)
#endif  // SANITIZER_WINDOWS
