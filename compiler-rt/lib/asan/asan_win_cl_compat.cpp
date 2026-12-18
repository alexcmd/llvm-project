//===-- asan_win_cl_compat.cpp --------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt SANITIZER-CL: objects compiled by cl.exe with /fsanitize=address
// carry /INCLUDE:__you_must_link_with_VCAsan_lib and a /DEFAULTLIB of cl's own
// (LIBVCASAN, LIBVCASAND, VCASAN, VCASAND by C runtime; observed, cl 19.51).
// Everything else they reference is this runtime's ABI (__asan_report_*,
// __asan_shadow_memory_dynamic_address, 64-byte .ASAN$GL global records), and
// cl links them without that library under /fsanitize-address-vcasan-lib-
// (/fno-sanitize-address-vcasan-lib). lld-link resolves the four library
// names to clang_rt.cl_compat-<arch>.lib when they are not found; this member
// defines the symbol the objects ask for.
//
//===----------------------------------------------------------------------===//
#include "sanitizer_common/sanitizer_platform.h"
#if SANITIZER_WINDOWS
extern "C" char __you_must_link_with_VCAsan_lib = 0;
#endif  // SANITIZER_WINDOWS
