// The scope number MSVC gives a closure (<lambda_N>@?S) when the lambda is not
// directly in a block: ?0 for an if, while, plain for or do in a function
// body, the number of a switch or range-based for; in a lambda body the
// nearest block or the scope of a statement with a declaration as
// init-statement (an if or switch with one spends one more scope number); two
// lambda numbers for each lambda of a range initializer in a function body.
// Templates keep ?0, a resolved 'if constexpr' splices its kept branch into
// the enclosing block. The expected names were observed with cl 19.51 (x64,
// /std:c++20).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -include %s -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -x c++-header -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -include-pch %t.pch -emit-llvm %s -o - | FileCheck %s

#ifndef HEADER
#define HEADER
template <class F> int call(F f) { f(); return 0; }
int g(int);
extern int arr[3];
#define L(x) [] { g(x); }
#define LB(name, body) inline void name(int n) { call([n] { body }); }

// Function body: an if, while, plain for or do as the nearest scope gives ?0.
inline void f01(int n) { if (n) call(L(1)); }
inline void f02(int n) { if (n) { call(L(1)); } }
inline void f03(int n) { if (n) call(L(1)); else call(L(2)); }
inline void f04(int n) { if (int k = g(n)) call(L(1)); }
inline void f05(int n) { if (int k = g(n); k) call(L(1)); }
inline void f06(int n) { if (call(L(1)), n) call(L(2)); }
inline void f07(int n) { if (n) call(L(1)); else if (g(n)) call(L(2)); else call(L(3)); }
inline void f08(int n) { if (n) call(L(1)); if (n) { call(L(2)); } }
inline void f09(int n) { while (n) call(L(1)); }
inline void f10(int n) { while (call(L(1))) g(n); }
inline void f11(int n) { for (int i = 0; i < n; ++i) call(L(1)); }
inline void f12(int n) { for (call(L(1)); g(n);) g(n); }
inline void f13(int n) { for (; g(n); call(L(1))) g(n); }
inline void f14(int n) { do call(L(1)); while (g(n)); }
inline void f15(int n) { { } do g(n); while (call(L(1))); }
inline void f16(int n) { if constexpr (true) call(L(1)); }
inline void f17(int n) { switch (n) { case 1: if (n) call(L(1)); } }
// ... a switch or a range-based for gives its number.
inline void f18(int n) { switch (n) case 1: call(L(1)); }
inline void f19(int n) { for (int x : arr) call(L(1)); }
inline void f20(int n) { if (n) ; else for (int x : arr) call(L(1)); }
inline void f21(int n) { if (n) switch (n) case 1: call(L(1)); }
inline void f22(int n) { for (call(L(1)); int x : arr) g(x); }
inline void f23(int n) { if (n) call([] { if (g(0)) call(L(1)); { call(L(2)); } }); }
struct C { void m(int n) { if (n) call(L(1)); } };
inline void f24(int n) { struct Loc { static void f(int n) { while (n) call(L(1)); } }; Loc::f(n); }

// Function body: a lambda of a range initializer spends two lambda numbers.
inline void r01(int n) { call(L(1)); for (int x : (call(L(2)), arr)) call(L(3)); call(L(4)); }
inline void r02(int n) { for (int x : (call(L(1)), call(L(2)), arr)) g(x); }
inline void r03(int n) { for (int x : (call([] { call(L(1)); }), arr)) g(x); }
inline void r04(int n) { for (int x : (call(L(1)), arr)) for (int y : (call(L(2)), arr)) g(y); }

// Lambda body: the nearest block, or the scope of an if, switch or plain for
// with a declaration as init-statement, or of a range-based for with an
// init-statement.
LB(l01, { { if (n) call(L(1)); } })
LB(l02, for (int x : arr) call(L(1));)
LB(l03, switch (n) case 1: call(L(1));)
LB(l04, for (int i = 0; i < n; ++i) if (i) call(L(1));)
LB(l05, if (n) for (int i = 0; i < n; ++i) call(L(1));)
LB(l06, if (n) { for (int x : arr) call(L(1)); })
LB(l07, for (int y = 0; int x : arr) call(L(1));)
LB(l08, if (int k = g(n); k) call(L(1));)
LB(l09, if (int k = g(n); k) {} else call(L(1));)
LB(l10, if (int k = g(n); k) { call(L(1)); } { call(L(2)); })
LB(l11, switch (int k = g(n); k) { case 1: call(L(1)); } { call(L(2)); })
LB(l12, for (int y = 0; int x : arr) { call(L(1)); } { call(L(2)); })
LB(l13, if (g(n); n) call(L(1));)
LB(l14, call(L(1)); for (int i = 0; i < n; ++i) call(L(2)); do call(L(3)); while (g(n));)
LB(l15, for (int x : (call(L(1)), arr)) g(x);)

// Templates.
template <class T> void t01(T n) { if (n) call(L(1)); if (n) { call(L(2)); } if constexpr (sizeof(T) == 4) call(L(3)); }
template <class T> void t02(T n) { call(L(1)); for (int x : (call(L(2)), arr)) call(L(3)); call(L(4)); }
template <class T> void t03(T n) { for (T i = 0; i < n; ++i) call(L(1)); while (n) call(L(2)); }
#else
int arr[3];
void use() {
  f01(1); f02(1); f03(1); f04(1); f05(1); f06(1); f07(1); f08(1); f09(1); f10(1);
  f11(1); f12(1); f13(1); f14(1); f15(1); f16(1); f17(1); f18(1); f19(1); f20(1);
  f21(1); f22(1); f23(1); C().m(1); f24(1);
  r01(1); r02(1); r03(1); r04(1);
  l01(1); l02(1); l03(1); l04(1); l05(1); l06(1); l07(1); l08(1); l09(1); l10(1);
  l11(1); l12(1); l13(1); l14(1); l15(1);
  t01(1); t02(1); t03(1);
}
#endif

// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0???$t01@H@@YAXH@Z@@@YAHV<lambda_1>@?0???$t01@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0???$t03@H@@YAXH@Z@@@YAHV<lambda_1>@?0???$t03@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f01@@YAXH@Z@@@YAHV<lambda_1>@?0??f01@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f03@@YAXH@Z@@@YAHV<lambda_1>@?0??f03@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f04@@YAXH@Z@@@YAHV<lambda_1>@?0??f04@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f05@@YAXH@Z@@@YAHV<lambda_1>@?0??f05@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f06@@YAXH@Z@@@YAHV<lambda_1>@?0??f06@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f07@@YAXH@Z@@@YAHV<lambda_1>@?0??f07@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f08@@YAXH@Z@@@YAHV<lambda_1>@?0??f08@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f09@@YAXH@Z@@@YAHV<lambda_1>@?0??f09@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f10@@YAXH@Z@@@YAHV<lambda_1>@?0??f10@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f11@@YAXH@Z@@@YAHV<lambda_1>@?0??f11@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f12@@YAXH@Z@@@YAHV<lambda_1>@?0??f12@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f13@@YAXH@Z@@@YAHV<lambda_1>@?0??f13@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f14@@YAXH@Z@@@YAHV<lambda_1>@?0??f14@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f16@@YAXH@Z@@@YAHV<lambda_1>@?0??f16@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f17@@YAXH@Z@@@YAHV<lambda_1>@?0??f17@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f23@@YAXH@Z@@@YAHV<lambda_1>@?0??f23@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??f@Loc@?1??f24@@YAXH@Z@SAXH@Z@@@YAHV<lambda_1>@?0??f@Loc@?1??f24@@YAXH@Z@SAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?0??m@C@@QEAAXH@Z@@@YAHV<lambda_1>@?0??m@C@@QEAAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???$t02@H@@YAXH@Z@@@YAHV<lambda_1>@?1???$t02@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?0??f23@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?0??f23@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?1??l02@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?1??l02@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?1??l03@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?1??l03@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?1??l13@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?1??l13@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?1??l14@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?1??l14@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R1?1??l15@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R0?1??l15@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1???R<lambda_2>@?2??r03@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?1???R<lambda_2>@?2??r03@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??f15@@YAXH@Z@@@YAHV<lambda_1>@?1??f15@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l01@@YAXH@Z@@@YAHV<lambda_1>@?1??l01@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l02@@YAXH@Z@@@YAHV<lambda_1>@?1??l02@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l03@@YAXH@Z@@@YAHV<lambda_1>@?1??l03@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l04@@YAXH@Z@@@YAHV<lambda_1>@?1??l04@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l05@@YAXH@Z@@@YAHV<lambda_1>@?1??l05@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l06@@YAXH@Z@@@YAHV<lambda_1>@?1??l06@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l07@@YAXH@Z@@@YAHV<lambda_1>@?1??l07@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l08@@YAXH@Z@@@YAHV<lambda_1>@?1??l08@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l09@@YAXH@Z@@@YAHV<lambda_1>@?1??l09@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l10@@YAXH@Z@@@YAHV<lambda_1>@?1??l10@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l11@@YAXH@Z@@@YAHV<lambda_1>@?1??l11@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l12@@YAXH@Z@@@YAHV<lambda_1>@?1??l12@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l13@@YAXH@Z@@@YAHV<lambda_1>@?1??l13@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l14@@YAXH@Z@@@YAHV<lambda_1>@?1??l14@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??l15@@YAXH@Z@@@YAHV<lambda_1>@?1??l15@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?1??r01@@YAXH@Z@@@YAHV<lambda_1>@?1??r01@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2???R1?1??l04@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?2???R0?1??l04@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2???R1?1??l07@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?2???R0?1??l07@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2???R1?1??l08@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?2???R0?1??l08@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2???R1?1??l09@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?2???R0?1??l09@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2??f18@@YAXH@Z@@@YAHV<lambda_1>@?2??f18@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?2??f22@@YAXH@Z@@@YAHV<lambda_1>@?2??f22@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?3???R1?1??l01@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?3???R0?1??l01@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4???R1?1??l05@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?4???R0?1??l05@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4???R1?1??l06@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?4???R0?1??l06@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4???R1?1??l11@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?4???R0?1??l11@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4??f02@@YAXH@Z@@@YAHV<lambda_1>@?4??f02@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4??f19@@YAXH@Z@@@YAHV<lambda_1>@?4??f19@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?4??f21@@YAXH@Z@@@YAHV<lambda_1>@?4??f21@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?5???R1?1??l10@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?5???R0?1??l10@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?6???R1?1??l12@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_1>@?6???R0?1??l12@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_1>@?7??f20@@YAXH@Z@@@YAHV<lambda_1>@?7??f20@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?0???$t03@H@@YAXH@Z@@@YAHV<lambda_2>@?0???$t03@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?0??f03@@YAXH@Z@@@YAHV<lambda_2>@?0??f03@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?0??f06@@YAXH@Z@@@YAHV<lambda_2>@?0??f06@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?0??f07@@YAXH@Z@@@YAHV<lambda_2>@?0??f07@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?2???R<lambda_1>@?1??l14@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_2>@?2???R<lambda_1>@?1??l14@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?2??r03@@YAXH@Z@@@YAHV<lambda_2>@?2??r03@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?2??r04@@YAXH@Z@@@YAHV<lambda_2>@?2??r04@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?4???R<lambda_1>@?0??f23@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_2>@?4???R<lambda_1>@?0??f23@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?5???R<lambda_1>@?1??l11@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_2>@?5???R<lambda_1>@?1??l11@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?6???$t01@H@@YAXH@Z@@@YAHV<lambda_2>@?6???$t01@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?6???R<lambda_1>@?1??l10@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_2>@?6???R<lambda_1>@?1??l10@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?6??f08@@YAXH@Z@@@YAHV<lambda_2>@?6??f08@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_2>@?7???R<lambda_1>@?1??l12@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_2>@?7???R<lambda_1>@?1??l12@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?0??f07@@YAXH@Z@@@YAHV<lambda_3>@?0??f07@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?1???$t01@H@@YAXH@Z@@@YAHV<lambda_3>@?1???$t01@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?1???R<lambda_1>@?1??l14@@YAXH@Z@QEBA@XZ@@@YAHV<lambda_3>@?1???R<lambda_1>@?1??l14@@YAXH@Z@QEBA@XZ@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?2???$t02@H@@YAXH@Z@@@YAHV<lambda_3>@?2???$t02@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?2??r01@@YAXH@Z@@@YAHV<lambda_3>@?2??r01@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_3>@?2??r02@@YAXH@Z@@@YAHV<lambda_3>@?2??r02@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_4>@?2??r02@@YAXH@Z@@@YAHV<lambda_4>@?2??r02@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_4>@?4???$t02@H@@YAXH@Z@@@YAHV<lambda_4>@?4???$t02@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_4>@?4??r01@@YAXH@Z@@@YAHV<lambda_4>@?4??r01@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_4>@?5??r04@@YAXH@Z@@@YAHV<lambda_4>@?5??r04@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_5>@?1???$t02@H@@YAXH@Z@@@YAHV<lambda_5>@?1???$t02@H@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$call@V<lambda_5>@?1??r01@@YAXH@Z@@@YAHV<lambda_5>@?1??r01@@YAXH@Z@@Z"(
