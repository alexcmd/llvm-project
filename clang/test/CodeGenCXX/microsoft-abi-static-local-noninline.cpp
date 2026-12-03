// Scope numbers of statics and local classes in non-inline functions (internal
// symbols) as MSVC gives them: the same numbers as in an inline function. The
// expected names were observed with cl 19.44 (x64).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fno-threadsafe-statics -emit-llvm %s -o - | FileCheck %s --check-prefix=NOTS
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fclang-abi-compat=23 -emit-llvm %s -o - | FileCheck %s --check-prefix=C23

int mk(int);
struct Pair { int a, b; };
Pair mkp();
int f1(int c) { if (c) { static int o = mk(1); return o; } return 0; }
int f2(int c) { auto l = [] { return 1; }; l(); if (c) { static int o = mk(2); return o; } return 0; }
int f3(int c) { static int a = mk(3); { static int b = mk(4); } if (c) { static int o = mk(5); return o; } return a; }
int f4(int c) { auto l = [] { if (1) { static int q = mk(6); return q; } return 0; }; return l(); }
int f5(int c) { if (c) { struct L { static int g() { static int z = mk(7); return z; } }; return L::g(); } return 0; }
namespace { int f6(int c) { if (c) { static int o = mk(8); return o; } return 0; } }
int f7(int c) { if (c) { static auto [x, y] = mkp(); return x + y; } return 0; }
int use() { return f6(1); }
template <typename T> void tf(T) {}
void h(int c) { if (c) { enum {} E; tf(E); } { struct {} S; tf(S); } }

// CHECK-DAG: @"?o@?4??f1@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?$TSS0@?4??f1@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?o@?4??f2@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?a@?1??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?b@?2??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?o@?5??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?$TSS0@?1??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?$TSS1@?2??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?$TSS2@?5??f3@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?q@?4???R<lambda_1>@?1??f4@@YAHH@Z@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?z@?1??g@L@?4??f5@@YAHH@Z@SAHXZ@4HA" = internal global
// CHECK-DAG: @"?o@?4??f6@?A0x{{[0-9A-Fa-f]+}}@@YAHH@Z@4HA" = internal global
// CHECK-DAG: @"?$S1@?4??f7@@YAHH@Z@4UPair@@A" = internal global
// CHECK-DAG: define internal {{.*}}@"?g@L@?4??f5@@YAHH@Z@SAHXZ"
// CHECK-DAG: define {{.*}}@"??$tf@W4<unnamed-type-E>@?4??h@@YAXH@Z@@@YAXW4<unnamed-type-E>@?4??h@@YAXH@Z@@Z"(
// CHECK-DAG: define {{.*}}@"??$tf@U<unnamed-type-S>@?5??h@@YAXH@Z@@@YAXU<unnamed-type-S>@?5??h@@YAXH@Z@@Z"(

// NOTS-DAG: @"?$S1@?4??f1@@YAHH@Z@4IA" = internal global

// C23-DAG: @"?o@?1??f1@@YAHH@Z@4HA" = internal global
// C23-DAG: @"?o@?1??f3@@YAHH@Z@4HA" = internal global
