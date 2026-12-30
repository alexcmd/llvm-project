// REQUIRES: x86-registered-target
// CL-NAN-SIGN: cl.exe 14.51 gives the NaN of the x86 instructions, so no fold moves, drops or adds a sign change.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -fms-cl-rules -O2 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -fms-cl-rules -O2 -S %s -o - \
// RUN:   | FileCheck --check-prefix=ASM %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -O2 -emit-llvm %s -o - \
// RUN:   | FileCheck --check-prefix=OTHER %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -fms-extensions \
// RUN:   -fms-compatibility -fms-cl-rules -O2 -ffast-math -Wno-nan-infinity-disabled -emit-llvm %s -o - \
// RUN:   | FileCheck %s --check-prefix=FAST

// CHECK-DAG: @inf_zero = {{.*}}global double -qnan
// CHECK-DAG: @inf_inf = {{.*}}global double -qnan
// CHECK-DAG: @inf_div = {{.*}}global double -qnan
// CHECK-DAG: @inf_zerof = {{.*}}global float -qnan
// CHECK-DAG: @plus_nan = {{.*}}global double +qnan
// OTHER-DAG: @inf_zero = {{.*}}global double +qnan
double inf_zero = __builtin_inf() * 0.0;
double inf_inf = __builtin_inf() - __builtin_inf();
double inf_div = __builtin_inf() / __builtin_inf();
float inf_zerof = __builtin_inff() * 0.0f;
double plus_nan = __builtin_nan("") + 1.0;

// CHECK-LABEL: @mul_m1(
// CHECK: fmul double %a, -1.{{.*}}
// OTHER-LABEL: @mul_m1(
// OTHER: fneg double %a
// ASM-LABEL: mul_m1:
// ASM: mulsd
// ASM-NOT: xorp
// ASM: retq
double mul_m1(double a) { return a * -1.0; }

// CHECK-LABEL: @zero_minus(
// CHECK: fsub double -0.{{.*}}, %a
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

// CL-ABS-SELECT: cl.exe (/O2, /fp:precise) folds 'a < 0 ? -a : a' to fabs and 'a < 0 ? a : -a' to -fabs.
double abs_lt(double a) { return a < 0 ? -a : a; }
// CHECK-LABEL: @abs_lt(
// CHECK: call double @llvm.fabs.f64(double %a)
double abs_le(double a) { return a <= 0 ? -a : a; }
// CHECK-LABEL: @abs_le(
// CHECK: call double @llvm.fabs.f64(double %a)
double nabs_lt(double a) { return a < 0 ? a : -a; }
// CHECK-LABEL: @nabs_lt(
// CHECK: call double @llvm.fabs.f64(double %a)
// CHECK: fneg double
// CL-ABS-SELECT: the forms with '>' stay a select (cl gives -0.0 for 'a >= 0 ? a : -a' on -0.0).
double abs_ge(double a) { return a >= 0 ? -a : a; }
// CHECK-LABEL: @abs_ge(
// CHECK: select i1 {{.*}}, double
double nabs_ge(double a) { return a >= 0 ? a : -a; }
// CHECK-LABEL: @nabs_ge(
// CHECK: select i1 {{.*}}, double %a,

// CL-NAN-SIGN: under /fp:fast cl.exe still flips the sign of a NaN product only with the unary minus.
double neg_mul_fast(double a, double b) { return -(a * b); }
// FAST-LABEL: @neg_mul_fast(
// FAST: {{^}}  %mul = fmul {{.*}}double %{{.*}}, %{{.*}}
// FAST-NEXT: {{^}}  %fneg = fneg {{.*}}double %mul
// FAST-NEXT: ret double

// CL-NAN-SIGN: a sign change that is not next to arithmetic still folds.
// CHECK-LABEL: @neg_neg(
// CHECK-NEXT: entry:
// CHECK-NEXT: ret double %a
double neg_neg(double a) { return -(-a); }
