// The translation-unit count MSVC names lambdas of default arguments, default
// member initializers and static data members after (<lambda_N_>, <lambda_N>)
// in templates: an inline static data member of a class template counts when
// the class is instantiated (here at sizeof); the default argument of a
// templated function is instantiated again at each use, also in each
// instantiation of a function template, with a new lambda that has its own
// statics (cl 19.44 has <lambda_4_> and <lambda_5_> for the two calls of
// ft<char>, <lambda_7_> and <lambda_8_> for D<int>::md, <lambda_14_> and
// <lambda_15_> for body<int> and body<char>, and no <lambda_2_>). The names
// were observed with cl 19.44 (x64).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s --check-prefix=NO2

int mk(int);
template <class T> int ft(int a = [] { static int k = mk(1); return k; }()) { return a; }
template <class T> struct D { int md(int a = [] { static int s = mk(2); return s; }()) { return a; } };
template <class T> struct I { static inline int x = [] { static int i = mk(3); return i; }(); };
template <class T> struct C { static constexpr auto t = [] { static int h = mk(4); return h; }; };
struct A0 { int m = [] { static int v = mk(10); return v; }(); };
template <class T> int body() { return ft<long>(); }
struct A1 { int m = [] { static int v = mk(11); return v; }(); };
int u1() { return ft<char>() + ft<char>(); }
struct A2 { int m = [] { static int v = mk(12); return v; }(); };
int u2() { D<int> d; return d.md(); }
int u3() { D<int> d; return d.md(); }
struct A3 { int m = [] { static int v = mk(13); return v; }(); };
int u4() { return (int)sizeof(I<long>) + (int)sizeof(C<long>); }
struct A4 { int m = [] { static int v = mk(14); return v; }(); };
int u5() { return body<int>() + body<char>() + I<long>::x + C<long>::t(); }
struct A5 { int m = [] { static int v = mk(15); return v; }(); };
int u6() { return A0().m + A1().m + A2().m + A3().m + A4().m + A5().m; }

// CHECK-DAG: @"?v@?1???R<lambda_1_>@A0@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?v@?1???R<lambda_3_>@A1@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?v@?1???R<lambda_6_>@A2@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?v@?1???R<lambda_9_>@A3@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?v@?1???R<lambda_12_>@A4@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?v@?1???R<lambda_13_>@A5@@QEBA@XZ@4HA" = linkonce_odr
// CHECK-DAG: @"?i@?1???R<lambda_10>@?$I@J@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?h@?1???R<lambda_11>@?$C@J@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?k@?1???R<lambda_4_>@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?s@?1???R<lambda_7_>@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?k@?1???R<lambda_5_>@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?s@?1???R<lambda_8_>@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?k@?1???R<lambda_14_>@@QEBA@XZ@4HA" = internal
// CHECK-DAG: @"?k@?1???R<lambda_15_>@@QEBA@XZ@4HA" = internal

// CHECK-LABEL: define dso_local noundef i32 @"?u1@@YAHXZ"()
// CHECK-DAG: call noundef i32 @"??R<lambda_4_>@@QEBA@XZ"
// CHECK-DAG: call noundef i32 @"??R<lambda_5_>@@QEBA@XZ"

// NO2-NOT: lambda_2_
