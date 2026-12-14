// CL-NO-INT128-FLT16, CL-NO-COMPLEX (F134): macros that advertise a feature
// cl 14.51 does not have and whose helpers a cl-mode runtime does not ship.
// cl predefines neither __SIZEOF_INT128__ nor any __FLT16_* macro, and it
// predefines __STDC_NO_COMPLEX__ from /std:c11 on (measured with /EP). Without
// the clang identity (the cl mode default) clang does the same; with it the
// upstream set is back. The types stay usable as extensions in both modes.

// cc1, all predefined macros.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -fno-ms-clang-identity -x c -std=c17 -E -dM %s | FileCheck %s --check-prefix=HIDDEN-C \
// RUN:   --implicit-check-not=__SIZEOF_INT128__ --implicit-check-not=__FLT16_
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -fno-ms-clang-identity -x c -std=c17 -fms-no-stdc-version -E -dM %s \
// RUN:   | FileCheck %s --check-prefix=HIDDEN \
// RUN:   --implicit-check-not=__SIZEOF_INT128__ --implicit-check-not=__FLT16_ \
// RUN:   --implicit-check-not=__STDC_NO_COMPLEX__
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -fno-ms-clang-identity -x c++ -std=c++20 -E -dM %s | FileCheck %s --check-prefix=HIDDEN \
// RUN:   --implicit-check-not=__SIZEOF_INT128__ --implicit-check-not=__FLT16_ \
// RUN:   --implicit-check-not=__STDC_NO_COMPLEX__
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -x c -std=c17 -E -dM %s | FileCheck %s --check-prefix=IDENTITY \
// RUN:   --implicit-check-not=__STDC_NO_COMPLEX__
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -x c++ -std=c++20 -E -dM %s | FileCheck %s --check-prefix=IDENTITY \
// RUN:   --implicit-check-not=__STDC_NO_COMPLEX__

// HIDDEN-C-DAG: #define __STDC_NO_COMPLEX__ 1
// The macros of the types cl does have are untouched.
// HIDDEN-C-DAG: #define __STDC_VERSION__ 201710L
// HIDDEN-C-DAG: #define __FLT_MANT_DIG__ 24
// HIDDEN-DAG: #define __FLT_MANT_DIG__ 24
// HIDDEN-DAG: #define __SIZEOF_LONG_LONG__ 8

// IDENTITY-DAG: #define __SIZEOF_INT128__ 16
// IDENTITY-DAG: #define __FLT16_MANT_DIG__ 11
// IDENTITY-DAG: #define __FLT16_MAX__ 6.5504e+4F16
// IDENTITY-DAG: #define __FLT16_MIN__ 6.103515625e-5F16
// IDENTITY-DAG: #define __FLT16_EPSILON__ 9.765625e-4F16
// IDENTITY-DAG: #define __FLT16_DIG__ 3
// IDENTITY-DAG: #define __FLT16_DECIMAL_DIG__ 5
// IDENTITY-DAG: #define __FLT16_MAX_EXP__ 16
// IDENTITY-DAG: #define __FLT16_MAX_10_EXP__ 4
// IDENTITY-DAG: #define __FLT16_MIN_EXP__ (-13)
// IDENTITY-DAG: #define __FLT16_MIN_10_EXP__ (-4)

// The clang-cl driver: default mode, C with and without /std, C++, opt-out.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP -- %s \
// RUN:   | FileCheck %s --check-prefix=CL --implicit-check-not=_present
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c11 /EP -- %s \
// RUN:   | FileCheck %s --check-prefixes=CL,CL-STDC --implicit-check-not=_present
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c17 /EP -- %s \
// RUN:   | FileCheck %s --check-prefixes=CL,CL-STDC --implicit-check-not=_present
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:clatest /EP -- %s \
// RUN:   | FileCheck %s --check-prefixes=CL,CL-STDC --implicit-check-not=_present
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /TP /std:c++20 /EP -- %s \
// RUN:   | FileCheck %s --check-prefix=CL --implicit-check-not=_present
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c17 /EP \
// RUN:   /clang:-fms-clang-identity -- %s \
// RUN:   | FileCheck %s --check-prefix=CL-IDENTITY --implicit-check-not=no_complex_present

#ifndef TYPES
#ifdef __SIZEOF_INT128__
int128_present
#endif
#ifdef __FLT16_MAX__
flt16_max_present
#endif
#ifdef __FLT16_MANT_DIG__
flt16_mant_dig_present
#endif
#ifdef __STDC_NO_COMPLEX__
no_complex_present
#endif
probe_end
#endif

// CL-STDC:     no_complex_present
// CL:          probe_end
// CL-IDENTITY: int128_present
// CL-IDENTITY: flt16_max_present
// CL-IDENTITY: flt16_mant_dig_present
// CL-IDENTITY: probe_end

// The types are extensions in cl mode, as in upstream clang-cl: only their
// advertisement is gone.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -fno-ms-clang-identity -x c -std=c17 -fsyntax-only -verify -DTYPES %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -fno-ms-clang-identity -x c++ -std=c++20 -fsyntax-only -verify -DTYPES %s
// expected-no-diagnostics
#ifdef TYPES
__int128 wide(__int128 a, __int128 b) { return a + b; }
_Float16 half(_Float16 a, _Float16 b) { return a + b; }
#ifndef __cplusplus
double _Complex cplx(double _Complex a, double _Complex b) { return a + b; }
#endif
#endif
