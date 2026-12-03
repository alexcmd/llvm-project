// Names of lambdas and of the statics in their bodies as MSVC gives them: the
// closure's scope number (<lambda_N>@?S), a lambda body numbering its scopes
// from scratch (a 'for' with an init declaration takes its own number there),
// return types of lambda members, the static invoker, and the names of lambdas
// outside function bodies (<lambda> / <lambdaN> after a namespace-scope
// variable, <lambda_N> / <lambda_N_> after a TU-wide count for static data
// members, default member initializers and default arguments). The expected
// names were observed with cl 19.44 (x64 and x86).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include %s -emit-llvm %s -o - | FileCheck %s --check-prefix=X64
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include %s -emit-llvm %s -o - | FileCheck %s --check-prefix=X86
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -x c++-header -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include-pch %t.pch -emit-llvm %s -o - | FileCheck %s --check-prefix=X64
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fclang-abi-compat=23 -include %s -emit-llvm %s -o - | FileCheck %s --check-prefix=C23

#ifndef HEADER
#define HEADER
int mk(int);
using P = int *;
template <class A, class B> struct Pr { A a; B b; };
template <class A, class B> Pr(A, B) -> Pr<A, B>;

// Closure scope number, lambda numbering, scopes of a lambda body.
inline P b1(int c) {
  auto a = [] { static int v = mk(1); return &v; };
  if (c) { auto b = [] { static int v = mk(2); return &v; }; b(); }
  auto d = [c] {
    if (c) { static int la = mk(3); }
    for (int i = 0; i < c; ++i) { static int lc = mk(4); }
    return [] { static int v = mk(5); return &v; }();
  };
  d();
  if (c) { static int o = mk(6); }
  return a();
}

// Return types and invokers.
inline P r1() { return [] () -> P { static int v = mk(11); return &v; }(); }
inline P r2() { return [] (auto q) { static int v = mk(12); return &v; }(1); }
inline P r3() { return [] (auto q) -> decltype(auto) { static int v = mk(13); return &v; }(1); }
inline P r4() { P (*fp)() = [] { static int v = mk(14); return &v; }; return fp(); }

// Templates: discarded 'if constexpr' before a lambda.
template <class T> P t1() {
  if constexpr (sizeof(T) == 1) { auto a = [] { static int v = mk(21); return &v; }; a(); }
  { auto c = [] { static int v = mk(22); return &v; }; return c(); }
}

// Lambdas outside function bodies.
inline auto iv = [] { static int v = mk(31); return &v; };
inline auto ip = Pr{[] { static int v = mk(32); return &v; }, [] { static int v = mk(33); return &v; }};
template <class T> inline auto vt = [] { static T v = mk(34); return (P)&v; };
inline P d1(P p = [] { static int v = mk(35); return &v; }()) { return p; }
struct A1 { P a = [] { static int v = mk(36); return &v; }(); static inline auto s = [] { static int v = mk(37); return &v; }; P m(P p = [] { static int v = mk(38); return &v; }()) { return p; } };
#else
int use(int c) {
  A1 x;
  return !!b1(c) + !!r1() + !!r2() + !!r3() + !!r4() + !!t1<int>() + !!t1<char>() + !!iv() + !!ip.a() + !!ip.b() + !!vt<int>() + !!d1() + !!x.a + !!A1::s() + !!x.m();
}
#endif

// X64-DAG: @"?<lambda_invoker_cdecl>@<lambda_1>@?1??r4@@YAPEAHXZ@SA@XZ"
// X64-DAG: @"?ip@@3U?$Pr@V<lambda1>@ip@@V<lambda2>@ip@@@@A"
// X64-DAG: @"?iv@@3V<lambda>@iv@@A"
// X64-DAG: @"?la@?4???R<lambda_3>@?1??b1@@YAPEAHH@Z@QEBA@XZ@4HA"
// X64-DAG: @"?lc@?7???R<lambda_3>@?1??b1@@YAPEAHH@Z@QEBA@XZ@4HA"
// X64-DAG: @"?o@?7??b1@@YAPEAHH@Z@4HA"
// X64-DAG: @"?s@A1@@2V<lambda>@1@A"
// X64-DAG: @"?v@?1???$?RH@<lambda_1>@?1??r2@@YAPEAHXZ@QEBA?A_PH@Z@4HA"
// X64-DAG: @"?v@?1???$?RH@<lambda_1>@?1??r3@@YAPEAHXZ@QEBA?A_TH@Z@4HA"
// X64-DAG: @"?v@?1???R<lambda1>@ip@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda2>@ip@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda>@?$vt@H@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda>@iv@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?1???R<lambda_3>@?1??b1@@YAPEAHH@Z@QEBA@XZ@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?1??b1@@YAPEAHH@Z@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?1??r1@@YAPEAHXZ@QEBAPEAHXZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?1??r4@@YAPEAHXZ@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?2???$t1@D@@YAPEAHXZ@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1>@?2???$t1@H@@YAPEAHXZ@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_1_>@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_2>@?3???$t1@D@@YAPEAHXZ@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_2>@?4??b1@@YAPEAHH@Z@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_2>@A1@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_3_>@A1@@QEBA@XZ@4HA"
// X64-DAG: @"?v@?1???R<lambda_4_>@@QEBA@XZ@4HA"

// X86-DAG: @"?<lambda_invoker_cdecl>@<lambda_1>@?1??r4@@YAPAHXZ@SA@XZ"
// X86-DAG: @"?ip@@3U?$Pr@V<lambda1>@ip@@V<lambda2>@ip@@@@A"
// X86-DAG: @"?iv@@3V<lambda>@iv@@A"
// X86-DAG: @"?la@?4???R<lambda_3>@?1??b1@@YAPAHH@Z@QBE@XZ@4HA"
// X86-DAG: @"?lc@?7???R<lambda_3>@?1??b1@@YAPAHH@Z@QBE@XZ@4HA"
// X86-DAG: @"?o@?7??b1@@YAPAHH@Z@4HA"
// X86-DAG: @"?s@A1@@2V<lambda>@1@A"
// X86-DAG: @"?v@?1???$?RH@<lambda_1>@?1??r2@@YAPAHXZ@QBE?A_PH@Z@4HA"
// X86-DAG: @"?v@?1???$?RH@<lambda_1>@?1??r3@@YAPAHXZ@QBE?A_TH@Z@4HA"
// X86-DAG: @"?v@?1???R<lambda1>@ip@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda2>@ip@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda>@?$vt@H@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda>@iv@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?1???R<lambda_3>@?1??b1@@YAPAHH@Z@QBE@XZ@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?1??b1@@YAPAHH@Z@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?1??r1@@YAPAHXZ@QBEPAHXZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?1??r4@@YAPAHXZ@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?2???$t1@D@@YAPAHXZ@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1>@?2???$t1@H@@YAPAHXZ@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_1_>@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_2>@?3???$t1@D@@YAPAHXZ@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_2>@?4??b1@@YAPAHH@Z@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_2>@A1@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_3_>@A1@@QBE@XZ@4HA"
// X86-DAG: @"?v@?1???R<lambda_4_>@@QBE@XZ@4HA"

// C23-DAG: @"?v@?1???R<lambda_1>@?0??b1@@YAPEAHH@Z@QEBA?A?<auto>@@XZ@4HA"
// C23-DAG: @"?v@?1???R<lambda_2>@?0??b1@@YAPEAHH@Z@QEBA?A?<auto>@@XZ@4HA"
// C23-DAG: @"?v@?1???R<lambda_1>@?0??r1@@YAPEAHXZ@QEBA@XZ@4HA"
// C23-DAG: @"?v@?1???$?RH@<lambda_1>@?0??r2@@YAPEAHXZ@QEBA?A?<auto>@@H@Z@4HA"
// C23-DAG: @"?__invoke@<lambda_1>@?0??r4@@YAPEAHXZ@CA?A?<auto>@@XZ"
// C23-DAG: @"?v@?1???R<lambda_1>@iv@@QEBA?A?<auto>@@XZ@4HA"
// C23-DAG: @"?v@?1???R<lambda_1>@a@A1@@QEBA?A?<auto>@@XZ@4HA"
