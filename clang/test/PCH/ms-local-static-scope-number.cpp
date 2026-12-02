// An alias-declaration in a precompiled header and none in the main file must
// give the local statics of the main file the same names as when the header is
// included textually (the alias-declaration used to leave a flag on the
// translation-unit scope that only the textual inclusion carried over).
//
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -include %s -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

#ifndef HEADER
#define HEADER

int g();
template <int N> struct S {};
using A = S<32>;
template <class X> struct T {
  static int f() {
    if (g()) { static int b = g(); return b; }
    return 0;
  }
};

#else

// CHECK-DAG: @"?b@?4??f@Q@@SAHXZ@4HA"
// CHECK-DAG: @"?b@?4??f@?$T@H@@SAHXZ@4HA"
struct Q {
  static int f() {
    if (g()) { static int b = g(); return b; }
    return 0;
  }
};
int use() { return Q::f() + T<int>::f(); }

#endif
