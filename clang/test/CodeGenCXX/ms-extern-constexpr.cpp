// cl 14.51 (observed): without /Zc:externConstexpr 'extern constexpr' variables
// have internal linkage, unless they are declared before, inline, a template or
// exported.
// RUN: %clang_cc1 -std=c++17 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-internal-extern-constexpr -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,INT
// RUN: %clang_cc1 -std=c++17 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,EXT

// INT-DAG: @{{"?a@@3HB"|a}} = internal constant i32 1
// EXT-DAG: @"?a@@3HB" = dso_local constant i32 1
extern constexpr int a = 1;
// INT-DAG: @c = internal constant i32 2
// EXT-DAG: @c = dso_local constant i32 2
extern "C" constexpr int c = 2;

// CHECK-DAG: @"?before@@3HB" = dso_local constant i32 3
extern const int before;
extern constexpr int before = 3;
// CHECK-DAG: @"?inl@@3HB" = linkonce_odr dso_local constant i32 4
extern inline constexpr int inl = 4;
// CHECK-DAG: @"?expt@@3HB" = dso_local dllexport constant i32 5
extern __declspec(dllexport) constexpr int expt = 5;
// CHECK-DAG: @"?cnst@@3HB" = dso_local constant i32 6
extern const int cnst = 6;
// CHECK-DAG: @{{"?plain@@3HB"|plain}} = internal constant i32 7
constexpr int plain = 7;

const int *use[] = {&a, &c, &before, &inl, &expt, &cnst, &plain};
