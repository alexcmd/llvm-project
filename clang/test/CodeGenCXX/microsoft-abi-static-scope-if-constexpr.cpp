// Scope numbers (?N) of local statics and local types in instantiations with
// 'if constexpr': MSVC numbers a function template instantiation as if a
// resolved 'if constexpr' were replaced by the branch it keeps; members of
// class templates and non-templates keep both branches. The expected names
// were observed with cl 19.44 (x64 and x86).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include %s -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include %s -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -x c++-header -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -include-pch %t.pch -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fclang-abi-compat=23 -include %s -emit-llvm %s -o - | FileCheck %s --check-prefix=C23

#ifndef HEADER
#define HEADER

int g(int);

// CHECK-DAG: @"?a@?2???$b2@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3???$b2@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?a2@?2???$b2@$0A@@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3???$b2@$0A@@@YAHH@Z@4HA" = linkonce_odr
// C23-DAG: @"?a@?4???$b2@$00@@YAHH@Z@4HA" = linkonce_odr
// C23-DAG: @"?a2@?6???$b2@$0A@@@YAHH@Z@4HA" = linkonce_odr
// C23-DAG: @"?b@?7???$b2@$0A@@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b2(int c) { if constexpr (N) { static int a = g(1); c += a; } else { static int a2 = g(3); c += a2; } { static int b = g(2); c += b; } return c; }

// An unbraced kept statement sits in the enclosing scope.
// CHECK-DAG: @"?a@?1???$b5@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?2???$b5@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?2???$b5@$0A@@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b5(int c) { if constexpr (N) static int a = g(1); { static int b = g(2); c += b; } return c; }

// Nested statements in the kept branch, a 'while' in the kept 'else'.
// CHECK-DAG: @"?a@?5???$b6@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?6???$b6@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?a2@?4???$b6@$0A@@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?5???$b6@$0A@@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b6(int c) { if constexpr (N) { if (c) { static int a = g(1); c += a; } } else { while (c) { static int a2 = g(3); c += a2; } } { static int b = g(2); c += b; } return c; }

// else if constexpr chains.
// CHECK-DAG: @"?a@?2???$b7@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?a2@?2???$b7@$01@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?a3@?2???$b7@$02@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3???$b7@$02@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b7(int c) { if constexpr (N == 1) { static int a = g(1); c += a; } else if constexpr (N == 2) { static int a2 = g(3); c += a2; } else { static int a3 = g(4); c += a3; } { static int b = g(2); c += b; } return c; }

// An init-statement keeps the scope of the 'if'.
// CHECK-DAG: @"?a@?3???$b8@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?4???$b8@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3???$b8@$0A@@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b8(int c) { if constexpr (int k = N; N) { static int a = g(k); c += a; } { static int b = g(2); c += b; } return c; }

// Inside an ordinary 'if'.
// CHECK-DAG: @"?a1@?4???$b9@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?a@?5???$b9@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?6???$b9@$00@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?5???$b9@$0A@@@YAHH@Z@4HA" = linkonce_odr
template <int N> int b9(int c) { if (c) { if constexpr (N) { static int a = g(1); c += a; } static int a1 = g(5); c += a1; } { static int b = g(2); c += b; } return c; }

// Members of class templates keep the numbering of the pattern; member
// templates and members of local classes of function templates do not.
template <class T> struct TC {
  int m(int c) { if constexpr (sizeof(T) > 1) { static int a = g(1); c += a; } { static int b = g(2); c += b; } return c; }
  template <int N> int mt(int c) { if constexpr (N) { static int a = g(1); c += a; } { static int b = g(2); c += b; } return c; }
};
// CHECK-DAG: @"?a@?4??m@?$TC@H@@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?5??m@?$TC@H@@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?5??m@?$TC@D@@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?a@?2???$mt@$00@?$TC@D@@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3???$mt@$00@?$TC@D@@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?2???$mt@$0A@@?$TC@D@@{{.*}}@4HA" = linkonce_odr
template <int N> int lc(int c) { struct L { int f(int c) { if constexpr (N) { static int a = g(1); c += a; } { static int b = g(2); c += b; } return c; } }; return L().f(c); }
// CHECK-DAG: @"?a@?2??f@L@?1???$lc@$00@@YAHH@Z@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?3??f@L@?1???$lc@$00@@YAHH@Z@{{.*}}@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?2??f@L@?1???$lc@$0A@@@YAHH@Z@{{.*}}@4HA" = linkonce_odr

// Local types follow the same numbers.
// CHECK-DAG: @"?a@?2???$vt@$00@@YAHH@Z@4ULT@?2???$vt@$00@@YAHH@Z@A" = linkonce_odr
// CHECK-DAG: @"?b@?3???$vt@$00@@YAHH@Z@4ULT2@?3???$vt@$00@@YAHH@Z@A" = linkonce_odr
// CHECK-DAG: @"?b@?2???$vt@$0A@@@YAHH@Z@4ULT2@?2???$vt@$0A@@@YAHH@Z@A" = linkonce_odr
template <int N> int vt(int c) { if constexpr (N) { struct LT { int v = 1; }; static LT a; c += a.v; } { struct LT2 { int w = 2; }; static LT2 b; c += b.w; } return c; }

// A non-template counts the discarded branch.
// CHECK-DAG: @"?a2@?6??a3@@YAHH@Z@4HA" = linkonce_odr
// CHECK-DAG: @"?b@?7??a3@@YAHH@Z@4HA" = linkonce_odr
inline int a3(int c) { if constexpr (false) { static int a = g(1); c += a; } else { static int a2 = g(3); c += a2; } { static int b = g(2); c += b; } return c; }

#else

int use(int c) {
  return b2<0>(c) + b2<1>(c) + b5<0>(c) + b5<1>(c) + b6<0>(c) + b6<1>(c) + b7<1>(c) + b7<2>(c) + b7<3>(c) + b8<0>(c) + b8<1>(c) +
         b9<0>(c) + b9<1>(c) + TC<char>().m(c) + TC<int>().m(c) + TC<char>().mt<0>(c) + TC<char>().mt<1>(c) + lc<0>(c) + lc<1>(c) +
         vt<0>(c) + vt<1>(c) + a3(c);
}

#endif
