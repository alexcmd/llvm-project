// REQUIRES: x86-registered-target
// CL-NAN-SIGN: cl.exe (14.51, /Od and /O2, observed) gives the NaN of the x86
// instructions: the NaN of an invalid operation is negative, a NaN operand
// keeps its sign through +, -, * and /, and only a unary minus flips it. No
// fold may move, drop or add a sign change around arithmetic.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -fms-cl-rules -O2 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -fms-cl-rules -O2 -S %s -o - \
// RUN:   | FileCheck --check-prefix=ASM %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -O2 -emit-llvm %s -o - \
// RUN:   | FileCheck --check-prefix=OTHER %s

#define INF 1e999

// CHECK-DAG: @inf_zero = {{.*}}global double -qnan
// CHECK-DAG: @inf_inf = {{.*}}global double -qnan
// CHECK-DAG: @inf_div = {{.*}}global double -qnan
// CHECK-DAG: @inf_zerof = {{.*}}global float -qnan
// CHECK-DAG: @plus_nan = {{.*}}global double +qnan
// OTHER-DAG: @inf_zero = {{.*}}global double +qnan
double inf_zero = INF * 0.0;
double inf_inf = INF - INF;
double inf_div = INF / INF;
float inf_zerof = (float)INF * 0.0f;
double plus_nan = __builtin_nan("") + 1.0;

// CHECK-LABEL: @mul_m1(
// CHECK: fmul double %a, -1.0
// OTHER-LABEL: @mul_m1(
// OTHER: fneg double %a
// ASM-LABEL: mul_m1:
// ASM: mulsd
// ASM-NOT: xorp
// ASM: retq
double mul_m1(double a) { return a * -1.0; }

// CHECK-LABEL: @zero_minus(
// CHECK: fsub double -0.0{{.*}}, %a
// ASM-LABEL: zero_minus:
// ASM: subsd
// ASM: retq
double zero_minus(double a) { return -0.0 - a; }

// CHECK-LABEL: @neg_mul(
// CHECK: [[M:%.*]] = fmul double %a, %b
// CHECK: fneg double [[M]]
// ASM-LABEL: neg_mul:
// ASM: mulsd
// ASM: xorp
// ASM: retq
double neg_mul(double a, double b) { return -(a * b); }

// CHECK-LABEL: @neg_mul_const(
// CHECK: [[M:%.*]] = fmul double %a, 3.0
// CHECK: fneg double [[M]]
double neg_mul_const(double a) { return -(a * 3.0); }

// CHECK-LABEL: @mul_neg_neg(
// CHECK-COUNT-2: fneg double
// CHECK: fmul double
// OTHER-LABEL: @mul_neg_neg(
// OTHER-NOT: fneg
// OTHER: ret double
// ASM-LABEL: mul_neg_neg:
// ASM-COUNT-2: xorp
// ASM: mulsd
// ASM: retq
double mul_neg_neg(double a, double b) { return -a * -b; }

// CHECK-LABEL: @div_neg_neg(
// CHECK-COUNT-2: fneg double
// CHECK: fdiv double
double div_neg_neg(double a, double b) { return -a / -b; }

// CHECK-LABEL: @sub_neg(
// CHECK: [[N:%.*]] = fneg double %b
// CHECK: fsub double %a, [[N]]
// ASM-LABEL: sub_neg:
// ASM: xorp
// ASM: subsd
// ASM: retq
double sub_neg(double a, double b) { return a - (-b); }

// CHECK-LABEL: @add_neg(
// CHECK: [[N:%.*]] = fneg double %b
// CHECK: fadd double
// ASM-LABEL: add_neg:
// ASM: xorp
// ASM: addsd
// ASM: retq
double add_neg(double a, double b) { return a + (-b); }

// The sign changes that are not next to arithmetic still fold.
// CHECK-LABEL: @neg_neg(
// CHECK-NEXT: entry:
// CHECK-NEXT: ret double %a
double neg_neg(double a) { return -(-a); }
