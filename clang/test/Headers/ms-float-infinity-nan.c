// CL-IDENTITY(UCRT-INFINITY-NAN): with _MSC_VER and the UCRT, <float.h>
// leaves INFINITY/NAN to the UCRT's <math.h> (cl's <float.h> has neither),
// so either include order is free of macro redefinitions and the values are
// the C library's float constants. Without the UCRT, or without _MSC_VER,
// <float.h> still defines them. Deliberate deviation (cl identity, as cl 19.44
// /std:clatest): in C23 too, <float.h> has no INFINITY/NAN with the UCRT,
// although C23 7.7 wants them there (-std=c23 -DFLOAT_ONLY below).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=gnu17 -DFLOAT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=gnu17 -DMATH_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=gnu17 -DFLOAT_ONLY %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=c11 -DFLOAT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=c23 -DFLOAT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=c23 -DMATH_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=c23 -DFLOAT_ONLY %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ -std=gnu++17 -DFLOAT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ -std=gnu++20 -DMATH_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -x c++ -std=gnu++20 -DFLOAT_ONLY %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -isystem %S/Inputs/ms-ucrt-math -Wsystem-headers -Werror=macro-redefined -fsyntax-only -std=gnu17 -DFLOAT_FIRST %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fsyntax-only -std=gnu17 -DNO_UCRT %s
// Freestanding: no UCRT <math.h>, so <float.h> keeps its own definitions.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -isystem %S/Inputs/ms-ucrt-math -fsyntax-only -std=gnu17 -DNO_UCRT %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -isystem %S/Inputs/ms-ucrt-math -fsyntax-only -std=gnu17 -DGNU %s

#ifdef __cplusplus
#define SA(x) static_assert(x, #x)
#else
#define SA(x) _Static_assert(x, #x)
#endif

#if defined(FLOAT_FIRST) || defined(FLOAT_ONLY) || defined(NO_UCRT) ||       \
    defined(GNU)
#include <float.h>
#endif
#if defined(FLOAT_FIRST) || defined(MATH_FIRST)
#include <math.h>
#endif
#ifdef MATH_FIRST
#include <float.h>
#endif

#if defined(FLOAT_ONLY)
#if defined(INFINITY) || defined(NAN)
#error with the UCRT, <float.h> has no INFINITY/NAN (like cl)
#endif
#else
#define S(x) #x
#define XS(x) S(x)
#if defined(NO_UCRT) || defined(GNU)
// clang's own definition.
SA(sizeof(XS(INFINITY)) == sizeof("(__builtin_inff())"));
#else
// The UCRT stand-in's definition, whatever the include order.
SA(sizeof(XS(INFINITY)) == sizeof("((float)(1e+300 * 1e+300))"));
#endif
SA(sizeof(INFINITY) == sizeof(float));
SA(sizeof(NAN) == sizeof(float));
SA(__builtin_isinf(INFINITY) && INFINITY > 0);
SA(__builtin_isnan(NAN));
static const float inf_init = INFINITY;
static const double nan_init = NAN;
float use(void) { return inf_init + (float)nan_init; }
#endif
