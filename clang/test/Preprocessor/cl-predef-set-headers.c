// CL-PREDEF-SET: the predefined macros cl does not have are gone from the
// program, but the compiler's own headers still work with them: directly, from
// a PCH, from preprocessed output and from -frewrite-includes output.

// DEFINE: %{cc1} = %clang_cc1 -fms-extensions -fms-compatibility \
// DEFINE:   -fms-compatibility-version=19.51 -fno-ms-clang-identity \
// DEFINE:   -ffreestanding -Werror

// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -fsyntax-only %s
// RUN: %{cc1} -triple i686-pc-windows-msvc -std=c17 -target-feature +sse2 -fsyntax-only %s
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -x c++ -std=c++14 -fsyntax-only %s
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -x c++ -std=c++20 -fsyntax-only %s

// RUN: %{cc1} -triple x86_64-pc-windows-msvc -x c-header -std=c17 -DPCH -emit-pch -o %t.pch %s
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -DPCH -include-pch %t.pch -fsyntax-only %s

// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -E -o %t.i %s
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -x c-cpp-output -std=c17 -fsyntax-only %t.i
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -E -frewrite-includes -o %t.rw.c %s
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -fsyntax-only -Wno-gnu-line-marker %t.rw.c

// The private names are not printed as macros of the program.
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -E -dD %s | FileCheck %s --check-prefix=DD
// RUN: %{cc1} -triple x86_64-pc-windows-msvc -std=c17 -E -dM %s | FileCheck %s --check-prefix=DD
// DD-NOT: #define __openrt_pp_
// DD: #define FLT_DIG
// DD-NOT: #define __openrt_pp_

#ifndef HEADER
#define HEADER
#include <float.h>
#include <immintrin.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#ifndef __cplusplus
#include <stdatomic.h>
#endif
#endif

#ifndef PCH
#define USE
#elif defined(SECOND)
#define USE
#endif
#define SECOND

#ifdef USE
#if FLT_DIG != 6 || DBL_MANT_DIG != 53 || CHAR_BIT != 8 || INT_MAX != 2147483647
#error wrong limits
#endif
#if UINT64_MAX != 0xffffffffffffffff || INT32_MIN != -2147483647 - 1
#error wrong <stdint.h>
#endif

size_t size = sizeof(ptrdiff_t);
uintptr_t ptr = UINTPTR_MAX;
int method(void) { return FLT_EVAL_METHOD; }
__m128i sse2(__m128i a) { return _mm_add_epi32(a, _mm_set1_epi32(1)); }
#ifndef __cplusplus
_Atomic int counter;
int next(void) {
  return atomic_fetch_add_explicit(&counter, 1, memory_order_relaxed);
}
#endif

// None of them in the program.
#if defined(__SIZE_TYPE__) || defined(__FLT_DIG__) || defined(__SSE2__) ||     \
    defined(__x86_64__) || defined(__i386__) || defined(__ATOMIC_RELAXED) ||   \
    defined(__BYTE_ORDER__) || defined(__CHAR_BIT__) ||                        \
    defined(__has_feature) || defined(__has_builtin) ||                        \
    defined(__has_include_next) || defined(__FLT_EVAL_METHOD__)
#error a macro cl does not have
#endif

// So a program may define them, without a warning.
#define __SSE2__ 7
#define __SIZE_TYPE__ mine
#define __has_builtin(x) 3
#if __SSE2__ != 7 || __has_builtin(__builtin_trap) != 3
#error not the macro of the program
#endif
#endif
