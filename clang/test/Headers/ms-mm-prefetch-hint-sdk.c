// CL-IDENTITY(MM-PREFETCH-HINT): with _MSC_VER, <xmmintrin.h> defines cl's
// _MM_HINT_* values with the tokens <winnt.h> uses, so either include order
// is free of macro redefinitions; cl has no _MM_HINT_ET0/ET1. Without
// _MSC_VER the GNU values stay.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DUSE_INTRIN -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DUSE_INTRIN %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DUSE_IMMINTRIN -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DUSE_IMMINTRIN %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -fsyntax-only -DGNU %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -fsyntax-only -DGNU -x c++ %s
// A user-defined _MSC_VER on another target keeps the GNU values (the builtin
// keeps the GNU encoding there, CodeGen X86.cpp).
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -fsyntax-only -DGNU -D_MSC_VER=1944 %s
// RUN: %clang_cc1 -triple x86_64-w64-windows-gnu -ffreestanding -fsyntax-only -DGNU -D_MSC_VER=1944 %s
// Without the clang identity (no clang-only builtin macros) as well.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fno-ms-clang-identity -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fno-ms-clang-identity -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only -DWINNT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-itanium -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/Inputs/ms-sdk-hints -Wsystem-headers -Werror=macro-redefined -fsyntax-only %s

#ifdef __cplusplus
#define SA(x) static_assert(x, #x)
#else
#define SA(x) _Static_assert(x, #x)
#endif

#if defined(WINNT_FIRST)
#include <winnt.h>
#endif
#if defined(USE_INTRIN)
#include <intrin.h>
#elif defined(USE_IMMINTRIN)
#include <immintrin.h>
#else
#include <xmmintrin.h>
#endif
#if !defined(WINNT_FIRST) && !defined(GNU)
#include <winnt.h>
#endif

#ifdef GNU
SA(_MM_HINT_T0 == 3 && _MM_HINT_T1 == 2 && _MM_HINT_T2 == 1 &&
   _MM_HINT_NTA == 0 && _MM_HINT_ET0 == 7 && _MM_HINT_ET1 == 6);
#else
SA(_MM_HINT_T0 == 1 && _MM_HINT_T1 == 2 && _MM_HINT_T2 == 3 &&
   _MM_HINT_NTA == 0 && _MM_HINT_ENTA == 4);
#if defined(_MM_HINT_ET0) || defined(_MM_HINT_ET1)
#error cl has no _MM_HINT_ET0/_MM_HINT_ET1
#endif
#if defined(__x86_64__) || defined(_M_X64)
SA(_MM_HINT_IT0 == 7 && _MM_HINT_IT1 == 6);
#elif defined(_MM_HINT_IT0) || defined(_MM_HINT_IT1)
#error cl has _MM_HINT_IT0/_MM_HINT_IT1 on x64 only
#endif
#endif
