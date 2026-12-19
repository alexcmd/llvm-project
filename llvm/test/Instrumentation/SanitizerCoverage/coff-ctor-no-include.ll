; openrt F217: on COFF the sancov module ctor must not produce a linker
; directive (cl writes none). The ctor stays internal and outside any COMDAT,
; its .CRT$XCA entry is not associative (a GC root under /OPT:REF), and a
; selectany run-once flag keeps one init call per image.
; REQUIRES: x86-registered-target
; RUN: opt < %s -passes='module(sancov-module)' -sanitizer-coverage-level=1 -sanitizer-coverage-inline-8bit-counters=1 -sanitizer-coverage-pc-table=1 -S | FileCheck %s --check-prefix=IR
; RUN: opt < %s -passes='module(sancov-module)' -sanitizer-coverage-level=1 -sanitizer-coverage-inline-8bit-counters=1 -sanitizer-coverage-pc-table=1 | llc -O0 | FileCheck %s --check-prefix=ASM
; RUN: opt < %s -passes='module(sancov-module)' -sanitizer-coverage-level=1 -sanitizer-coverage-trace-pc-guard=1 | llc -O0 | FileCheck %s --check-prefix=ASM
; RUN: opt < %s -passes='module(sancov-module)' -sanitizer-coverage-level=1 -sanitizer-coverage-inline-bool-flag=1 | llc -O0 | FileCheck %s --check-prefix=ASM
target datalayout = "e-m:w-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc19.14.26433"

define void @foo() {
entry:
  ret void
}

; IR-NOT: $sancov.module_ctor_8bit_counters = comdat
; IR: $sancov.module_ctor_8bit_counters.once = comdat any
; IR: @llvm.global_ctors = appending global {{.*}} { i32 2, ptr @sancov.module_ctor_8bit_counters, ptr null }
; IR: @sancov.module_ctor_8bit_counters.once = linkonce_odr hidden global i8 0, comdat
; IR: define internal void @sancov.module_ctor_8bit_counters() #{{[0-9]+}} {
; IR-NEXT: once:
; IR-NEXT: [[V:%.*]] = load i8, ptr @sancov.module_ctor_8bit_counters.once
; IR-NEXT: [[C:%.*]] = icmp ne i8 [[V]], 0
; IR-NEXT: br i1 [[C]], label %done, label %[[BODY:.*]]
; IR: [[BODY]]:
; IR-NEXT: store i8 1, ptr @sancov.module_ctor_8bit_counters.once
; IR-NEXT: call void @__sanitizer_cov_8bit_counters_init(
; IR-NEXT: call void @__sanitizer_cov_pcs_init(
; IR-NEXT: ret void
; IR: done:
; IR-NEXT: ret void

; ASM-NOT: /INCLUDE:
; ASM: .section .CRT$XCA00002,"dr"{{(,unique,[0-9]+)?$}}
; ASM-NOT: /INCLUDE:
