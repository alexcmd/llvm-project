; REQUIRES: x86
; CL-NAN-SIGN: link-time code generation keeps the sign of a NaN as clang-cl
; does: a * -1.0 is a multiplication (a NaN keeps its sign), not a sign flip.

; RUN: llvm-as %s -o %t.obj
; RUN: lld-link /dll /noentry /export:f /export:g %t.obj /out:%t.dll
; RUN: llvm-objdump -d %t.dll | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

@_fltused = global i32 0
@llvm.used = appending global [1 x ptr] [ptr @_fltused], section "llvm.metadata"

; CHECK: mulsd
; CHECK-NEXT: retq
define double @f(double %a) {
  %r = fmul double %a, -1.0
  ret double %r
}

; CHECK: xorp
; CHECK-NEXT: subsd
; CHECK-NEXT: retq
define double @g(double %a, double %b) {
  %n = fneg double %b
  %r = fsub double %a, %n
  ret double %r
}
