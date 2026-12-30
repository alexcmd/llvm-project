// cl 14.51 takes a file of an unknown extension as C (D9024 with /c), so the empty file is named as C or C++.
// RUN: echo > %t.empty
// RUN: %clang_cl /TC %t.empty /E -Xclang -dM 2> /dev/null | FileCheck -match-full-lines %s --check-prefix=NOSTDC
// RUN: %clang_cl /TC %t.empty /E -Xclang -dM /Zc:__STDC__ 2> /dev/null | FileCheck -match-full-lines %s --check-prefix=YESSTDC
// __STDC__ should never be defined in C++ mode with fms-compatibility.
// RUN: %clang_cl /TP %t.empty /E -Xclang -dM 2>&1 | FileCheck %s --check-prefix=NOSTDC
// RUN: %clang_cl /TP %t.empty /E -Xclang -dM /Zc:__STDC__ 2>&1 | FileCheck %s --check-prefix=ZCSTDCIGNORED
// YESSTDC: #define __STDC__ 1
// NOSTDC-NOT: #define __STDC__ 1
// ZCSTDCIGNORED-NOT: #define __STDC__ 1
// ZCSTDCIGNORED: argument unused during compilation
