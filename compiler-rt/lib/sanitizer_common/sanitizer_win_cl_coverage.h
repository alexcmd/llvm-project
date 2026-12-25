//===-- sanitizer_win_cl_coverage.h -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: registration of the coverage data of objects compiled
// by cl.exe (/fsanitize-coverage=, /fsanitize=fuzzer) with this runtime, so
// they link with lld-link and run under libFuzzer or ASan. The layout below is
// what cl 19.51 objects show (symbol tables, sections, relocations):
//
//   kind                 begin marker / data / end marker (sections)
//   trace-pc-guard       .sancov$A __sancov$TracePCGuardStart, .sancov$B
//                        uint32 guards, .sancov$C __sancov$TracePCGuardEnd
//   inline-8bit-counters .sancov$D __sancov$8bitCountersStart, .sancov$E
//                        counters, .sancov$F __sancov$8bitCountersEnd
//   inline-bool-flag     .sancov$G __sancov$BoolFlagStart, .sancov$H flags,
//                        .sancov$I __sancov$BoolFlagEnd
//   pc-table             .sancovconst$J __sancov$PCTableStart, .sancovconst$K
//                        {pc, flags} 16-byte entries, one per counter or
//                        guard, .sancovconst$M __sancov$PCTableEnd
//
// The markers are 8 bytes, 8-aligned, COMDAT "any" (one per image); the data
// sections are 1-aligned and associative to their function. So the data
// starts 8 bytes after the begin marker; before the end marker the linker may
// pad up to the marker's alignment, which the PC table, where present, tells
// apart (its 16-byte entries leave no padding). Each object references
// _Sancov<kind>Used (no relocation) for the member of this library that
// registers its kind before the C++ initializers (.CRT$XCT) and, as cl's own
// libraries do, gives the same range to the matching cleanup function through
// atexit: when the DLL is unloaded or the program exits.
//
// A marker no object defines resolves to one dummy (/alternatename), so the
// range is empty. The init and cleanup functions are not given defaults: the ASan runtime
// thunks already route them to the ASan DLL, libFuzzer defines them, and
// without either the link fails as it does with cl.
//
//===----------------------------------------------------------------------===//
#ifndef SANITIZER_WIN_CL_COVERAGE_H
#define SANITIZER_WIN_CL_COVERAGE_H

#include "sanitizer_platform.h"
#if SANITIZER_WINDOWS
#include <stddef.h>
#include <stdint.h>

#include "sanitizer_win_defs.h"

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdollar-in-identifier-extension"
#endif

#define SANCOV_CL_MARKER_BYTES 8

extern "C" {
extern uint8_t __sancov$TracePCGuardStart[], __sancov$TracePCGuardEnd[];
extern uint8_t __sancov$8bitCountersStart[], __sancov$8bitCountersEnd[];
extern uint8_t __sancov$BoolFlagStart[], __sancov$BoolFlagEnd[];
extern uint8_t __sancov$PCTableStart[], __sancov$PCTableEnd[];
// From the C runtime the program is linked with; cl's libraries ask for it too.
int __cdecl atexit(void(__cdecl *)(void));
// The stand-in for a marker no object defines (selectany: one per image).
__declspec(selectany) uint8_t __sancov_cl_none[SANCOV_CL_MARKER_BYTES] = {0};
}
WIN_WEAK_ALIAS(__sancov$TracePCGuardStart, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$TracePCGuardEnd, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$8bitCountersStart, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$8bitCountersEnd, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$BoolFlagStart, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$BoolFlagEnd, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$PCTableStart, __sancov_cl_none)
WIN_WEAK_ALIAS(__sancov$PCTableEnd, __sancov_cl_none)

#pragma section(".CRT$XCT", long, read)
#define SANCOV_CL_INITIALIZER(PullName, Fn)                                    \
  extern "C" __declspec(allocate(".CRT$XCT")) void (*const PullName)(void) =  \
      Fn;

namespace __sancov_cl {
// Number of PC table entries (0 without a table).
inline size_t PCTableEntries() {
  uint8_t *b = __sancov$PCTableStart + SANCOV_CL_MARKER_BYTES;
  uint8_t *e = __sancov$PCTableEnd;
  return e > b ? (size_t)(e - b) / (2 * sizeof(uintptr_t)) : 0;
}

// [*begin, *end) of a kind with elements of Size bytes; false when empty. The
// alignment padding before the end marker is cut to the PC table's length.
inline bool Range(uint8_t *start, uint8_t *stop, size_t size, uint8_t **begin,
                  uint8_t **end) {
  uint8_t *b = start + SANCOV_CL_MARKER_BYTES;
  if (stop <= b)
    return false;
  size_t n = (size_t)(stop - b) / size;
  size_t pcs = PCTableEntries();
  if (pcs && pcs < n)
    n = pcs;
  if (!n)
    return false;
  *begin = b;
  *end = b + n * size;
  return true;
}
}  // namespace __sancov_cl

#endif  // SANITIZER_WINDOWS
#endif  // SANITIZER_WIN_CL_COVERAGE_H
