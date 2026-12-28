// CL-FP-TO-INT: values out of range (cl 14.51, observed; x86 = x64, every
// /arch, /Od = /O2). A constant: the integer modulo 2^N, 0 for an infinity or a
// NaN, and it is a constant expression. At run time: the signed 64-bit
// conversion; /fpcvt:IA gives all ones.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,PLAIN
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -target-feature +avx512f -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,BC
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fms-fpcvt-ia -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,IA
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -verify -DNOTCL -fsyntax-only %s

constexpr unsigned U = (unsigned)-1.5; // expected-error {{constant expression}} expected-note {{outside the range}}
#ifndef NOTCL
static_assert(U == 4294967295u, "");
static_assert((int)3e9 == -1294967296, "");
static_assert((int)__builtin_inf() == 0, "");
static_assert((unsigned char)300.0 == 44, "");

// CHECK-LABEL: define {{.*}} @"?constant@@YAHXZ"
// CHECK: ret i32 705032704
int constant() { return (int)5e9; }

// CHECK-LABEL: define {{.*}} @"?u32@@YAIN@Z"
// PLAIN: fptoui double %{{.*}} to i32
// BC: [[L:%.*]] = fptosi double %{{.*}} to i64
// BC: trunc i64 [[L]] to i32
// IA: [[L:%.*]] = fptosi double %{{.*}} to i64
// IA: [[R:%.*]] = trunc i64 [[L]] to i32
// IA: [[C:%.*]] = icmp ule i64 [[L]], 4294967295
// IA: select i1 [[C]], i32 [[R]], i32 -1
unsigned u32(double d) { return (unsigned)d; }

// CHECK-LABEL: define {{.*}} @"?u64@@YA_KN@Z"
// PLAIN: fptoui double %{{.*}} to i64
// BC: fptosi double
// BC: fsub double %{{.*}}, 0x43E0000000000000
// BC: fptosi double
// BC: ashr i64 %{{.*}}, 63
// IA: select i1 %{{.*}}, i64 %{{.*}}, i64 -1
unsigned long long u64(double d) { return (unsigned long long)d; }
#endif
