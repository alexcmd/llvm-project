// The comparison and the shift of an unsigned bit-field are unsigned in MSVC.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-compatibility -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -fms-extensions -emit-llvm -o - %s | FileCheck %s --check-prefix=STD

struct G {
  unsigned u5 : 5;
  unsigned __int64 q5 : 5;
} g;

// CHECK-LABEL: @less(
// CHECK: icmp ult i32
// STD-LABEL: @less(
// STD: icmp slt i32
int less(int n) { return g.u5 - 4 < n; }

// CHECK-LABEL: @shift(
// CHECK: lshr i32
// STD-LABEL: @shift(
// STD: ashr i32
int shift(void) { return (g.u5 - 4) >> 1; }

// CHECK-LABEL: @wide(
// CHECK: shl i64
// STD-LABEL: @wide(
// STD: shl i32
unsigned __int64 wide(void) { return g.q5 << 40; }
