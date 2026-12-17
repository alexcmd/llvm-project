// cl 19.51 numbers the guard bitsets of statics of functions that are not
// inline over the translation unit, in the order of the definitions and also
// for functions it does not emit (local symbols). Inline functions have ??_B,
// also with internal linkage. The expected names are cl's (x64).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fno-threadsafe-statics -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fno-threadsafe-statics -fclang-abi-compat=23 -emit-llvm %s -o - | FileCheck %s --check-prefix=C23
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -emit-llvm %s -o - | FileCheck %s --check-prefix=TSS

int f();
struct D { ~D(); int v; };

static int unref() { static int a = f(); return a; } // $S1
static int lateused();
int x0() { static int a = f(); return a; } // $S2
int cst() { static int a = 5; return ++a; } // none
int dt() { static D d; return d.v; } // $S3
namespace {
struct L {
  int m() { static int d = f(); return d; } // ??_B
  int o();
};
int L::o() { static int z = f(); return z; } // $S4
}
int many() { // $S5, $S6
#define S1(n) static int v##n = f();
#define S8(n) S1(n##0) S1(n##1) S1(n##2) S1(n##3) S1(n##4) S1(n##5) S1(n##6) S1(n##7)
  S8(1) S8(2) S8(3) S8(4) S1(50) S1(51)
  return v10 + v51;
}
int x2() { static int a = f(); return a + L().m() + L().o() + lateused(); } // $S7
static int lateused() { static int a = f(); return a; } // $S8
int tl() { thread_local int a = f(); static int b = f(); return a + b; } // $S9, $S10
int last() { static int a = f(); return a; } // $S11

// CHECK-DAG: @"?$S2@?1??x0@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S3@?1??dt@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"??_B?1??m@L@?A0x{{[0-9A-Fa-f]+}}@@QEAAHXZ@51" = internal global i32 0
// CHECK-DAG: @"?$S4@?1??o@L@?A0x{{[0-9A-Fa-f]+}}@@QEAAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S5@?1??many@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S6@?1??many@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S7@?1??x2@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S8@?1??lateused@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S9@?1??tl@@YAHXZ@4IA" = internal thread_local global i32 0
// CHECK-DAG: @"?$S10@?1??tl@@YAHXZ@4IA" = internal global i32 0
// CHECK-DAG: @"?$S11@?1??last@@YAHXZ@4IA" = internal global i32 0

// The 33rd and the 34th static share the second bitset.
// CHECK-LABEL: define dso_local noundef i32 @"?many@@YAHXZ"()
// CHECK: load i32, ptr @"?$S6@?1??many@@YAHXZ@4IA"
// CHECK-NEXT: and i32 {{.*}}, 1
// CHECK: load i32, ptr @"?$S6@?1??many@@YAHXZ@4IA"
// CHECK-NEXT: and i32 {{.*}}, 2

// C23-DAG: @"?$S1@?1??last@@YAHXZ@4IA" = internal global i32 0
// C23-DAG: @"?$S1@?1??x0@@YAHXZ@4IA" = internal global i32 0

// With thread-safe statics only thread_local ones take a bitset.
// TSS-DAG: @"?$S1@?1??tl@@YAHXZ@4IA" = internal thread_local global i32 0
