//===-- sanitizer_coverage_win_cleanup.cpp ------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt F244: linked with the runtime thunk into every module that uses the
// ASan DLL. The compiler registers a module's coverage sections in a
// constructor and emits nothing for its end, so libFuzzer kept using the
// counters and the PC table of a DLL after FreeLibrary. This gives them back.
//
// atexit in a DLL runs when that DLL is unloaded or the process exits.
// .CRT$XCT comes before the C++ initializers (.CRT$XCU), so the ranges are
// given back after the module's own destructors ran.
//
//===----------------------------------------------------------------------===//

#include "sanitizer_platform.h"
#if SANITIZER_WINDOWS
#  include <stdint.h>

extern "C" {
// The delimiters, sanitizer_coverage_win_sections.cpp. The data starts after
// the 8 bytes of the start delimiter.
extern uint64_t __start___sancov_cntrs;
extern uint8_t __stop___sancov_cntrs;
extern uint64_t __start___sancov_guards;
extern uint8_t __stop___sancov_guards;
extern uint64_t __start___sancov_pcs;
extern uint8_t __stop___sancov_pcs;

void __sanitizer_cov_trace_pc_guard_cleanup(uint32_t *start, uint32_t *stop);
void __sanitizer_cov_8bit_counters_cleanup(uint8_t *start, uint8_t *stop);
void __sanitizer_cov_pcs_cleanup(const uintptr_t *beg, const uintptr_t *end);

int __cdecl atexit(void(__cdecl *)(void));
}

template <class T, class Fn>
static void CleanupRange(uint64_t *start, uint8_t *stop, Fn cleanup) {
  T *b = reinterpret_cast<T *>(start + 1);
  T *e = reinterpret_cast<T *>(stop);
  if (b < e)
    cleanup(b, e);
}

static void __cdecl CleanupModuleCoverage() {
  CleanupRange<const uintptr_t>(&__start___sancov_pcs, &__stop___sancov_pcs,
                                __sanitizer_cov_pcs_cleanup);
  CleanupRange<uint8_t>(&__start___sancov_cntrs, &__stop___sancov_cntrs,
                        __sanitizer_cov_8bit_counters_cleanup);
  CleanupRange<uint32_t>(&__start___sancov_guards, &__stop___sancov_guards,
                         __sanitizer_cov_trace_pc_guard_cleanup);
}

static void __cdecl RegisterModuleCoverageCleanup() {
  atexit(CleanupModuleCoverage);
}

#  pragma section(".CRT$XCT", long, read)
extern "C" __declspec(allocate(".CRT$XCT")) void(
    __cdecl *const __sancov_module_cleanup_hook)(void) =
    RegisterModuleCoverageCleanup;
#endif  // SANITIZER_WINDOWS
