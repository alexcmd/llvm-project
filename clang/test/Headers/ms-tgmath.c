// CL-TGMATH: with a Windows SDK <tgmath.h> is the one of its UCRT, as with cl.
// The overloads of the clang header take _Complex, which the UCRT functions
// (_Fcomplex, _Dcomplex, _Lcomplex) do not accept.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fms-compatibility-version=19.51 -std=c17 \
// RUN:   -internal-isystem %S/Inputs/ms-ucrt-tgmath -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fms-compatibility-version=19.51 -std=c23 \
// RUN:   -internal-isystem %S/Inputs/ms-ucrt-tgmath -fsyntax-only -verify %s
// expected-no-diagnostics

#include <tgmath.h>

#ifndef TEST_UCRT_TGMATH
#error the tgmath.h of the SDK was not included
#endif
#ifndef __CLANG_TGMATH_H
#error the tgmath.h of the resource directory was not included
#endif
_Static_assert(sqrt(1.0f) == 1 && sqrt(1.0) == 2, "");
