// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -fsyntax-only -verify -DCLANG_ONLY -DGNU_ERRORS %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -fsyntax-only -verify -DCLANG_ONLY -DGNU_ERRORS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -emit-llvm -o - -DCLANG_ONLY %s | FileCheck %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -emit-llvm -o - -DCLANG_ONLY %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=norules -DNO_RULES %s

// CL-DECLSPEC-ALIGN: cl 19.44 (observed, x64 and x86; every static_assert
// below also holds with cl itself) never lowers an alignment with
// __declspec(align(n)) on a typedef or a variable; n stays the required
// alignment under #pragma pack. Arrays of such a typedef are not padded.
// The C4324 warnings expected below are the ones cl prints for this file.

#include <stddef.h>

#ifndef NO_RULES
typedef __declspec(align(1)) int T1;
typedef __declspec(align(2)) long long T2;
typedef __declspec(align(1)) double T3;
typedef int __declspec(align(1)) TP;      // placement after the type
using TU = __declspec(align(1)) int;
struct SI { int a; char b; };
typedef __declspec(align(2)) SI T4;
struct alignas(16) A16 { char c; }; // expected-warning {{'A16': structure was padded due to alignment specifier}}
typedef __declspec(align(1)) A16 T5;
typedef __declspec(align(8)) char C8;
typedef __declspec(align(1)) C8 TL;       // lower over a raised typedef
typedef __declspec(align(2)) T1 TT;       // raise over a lowered typedef

static_assert(alignof(T1) == 4 && sizeof(T1) == 4, "");
static_assert(alignof(T2) == 8 && alignof(T3) == 8, "");
static_assert(alignof(TP) == 4 && alignof(TU) == 4, "");
static_assert(alignof(T4) == 4 && alignof(T5) == 16, "");
static_assert(alignof(TL) == 8 && sizeof(TL) == 1, "");
static_assert(alignof(TT) == 4, "");
static_assert(sizeof(T1[3]) == 12 && alignof(T1[3]) == 4, "");

struct X { char c; T1 a[2]; };
static_assert(sizeof(X) == 12 && alignof(X) == 4 && offsetof(X, a) == 4, "");

#pragma pack(push, 1)
struct P1 { char c; T1 m; };
struct P1A { char c; T1 a[2]; };
struct P1T { char c; TT m; }; // expected-warning {{'P1T': structure was padded due to alignment specifier}}
struct P1L { char c; TL m; }; // expected-warning {{'P1L': structure was padded due to alignment specifier}}
#pragma pack(pop)
static_assert(sizeof(P1) == 5 && offsetof(P1, m) == 1 && alignof(P1) == 1, "");
static_assert(sizeof(P1A) == 9 && offsetof(P1A, a) == 1, "");
static_assert(sizeof(P1T) == 6 && offsetof(P1T, m) == 2 && alignof(P1T) == 2, "");
static_assert(sizeof(P1L) == 16 && offsetof(P1L, m) == 8 && alignof(P1L) == 8, "");
#pragma pack(push, 2)
struct P2 { char c; T1 m; }; // expected-warning {{'P2': structure was padded due to alignment specifier}}
#pragma pack(pop)
static_assert(sizeof(P2) == 6 && offsetof(P2, m) == 2, "");

// Arrays: elements sizeof apart, no padding to the typedef's alignment.
typedef __declspec(align(2)) char CA[3];
static_assert(sizeof(C8[3]) == 3 && alignof(C8[3]) == 8, "");
static_assert(sizeof(TL[3]) == 3, "");
static_assert(sizeof(CA) == 3 && sizeof(CA[3]) == 9 && alignof(CA[3]) == 2, "");
struct A8 { char c; C8 a[2]; }; // expected-warning {{'A8': structure was padded due to alignment specifier}}
static_assert(sizeof(A8) == 16 && offsetof(A8, a) == 8, "");

// Variables.
__declspec(align(1)) int g1;
__declspec(align(2)) long long g2;
T1 g3;
__declspec(align(1)) SI g4;
__declspec(align(1)) int ga[3];
static_assert(__alignof(g1) == 4 && __alignof(g2) == 8 && __alignof(g3) == 4, "");
static_assert(__alignof(g4) == 4 && __alignof(ga) == 4, "");
C8 gc8[3];

int f() {
  __declspec(align(1)) int l1 = 1;
  static __declspec(align(1)) int s1;
  static_assert(__alignof(l1) == 4 && __alignof(s1) == 4, "");
  return l1 + s1 + g1 + (int)g2 + g3 + g4.a + ga[0] + gc8[1];
}

// CHECK-DAG: @"?g1@@3HA" = dso_local global i32 0, align 4
// CHECK-DAG: @"?g2@@3_JA" = dso_local global i64 0, align 8
// CHECK-DAG: @"?g3@@3HA" = dso_local global i32 0, align 4
// CHECK-DAG: @"?ga@@3PAHA" = dso_local global [3 x i32] zeroinitializer, align {{4|8}}
// CHECK-DAG: @"?gc8@@3PADA" = dso_local global [3 x i8] zeroinitializer, align 8
// CHECK-LABEL: define {{.*}}@"?f@@YAHXZ"
// CHECK: %l1 = alloca i32, align 4
#endif

#ifdef GNU_ERRORS
// GNU aligned keeps its own rule: it lowers, and its arrays are rejected.
typedef int __attribute__((aligned(1))) G1;
static_assert(alignof(G1) == 1, "");
typedef char __attribute__((aligned(2))) G2;
G2 gg2[3]; // expected-error {{size of array element of type 'G2' (aka 'char') (1 bytes) isn't a multiple of its alignment (2 bytes)}}
#endif

#ifdef NO_RULES
// Without the cl language rules the attribute keeps the GNU meaning.
// norules-no-diagnostics
typedef __declspec(align(1)) int N1;
static_assert(alignof(N1) == 1, "");
__declspec(align(1)) int n1;
static_assert(__alignof(n1) == 1, "");
#endif
