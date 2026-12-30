; The frame fill of /RTCs (MSVCRuntimeChecks.cpp) in a function that is inlined:
; the fill is in the body, and values live across it.
; rep stosb writes rax, rcx and rdi, so they are outputs of the asm.
; As inputs only, the register allocator kept a value in rdi across the fill
; and read back what rep stosb had left there.
; RUN: llc -O2 -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"

declare void @g(i64, i64, i64, i64, i64, ptr)

define void @fill_in_body(i64 %n, i64 %m, i64 %o, i64 %p, i64 %q, i64 %r, ptr %buf, i1 %c) {
; CHECK-LABEL: fill_in_body:
; CHECK:       # %bb.0:
; rdi is a callee-saved register once the fill writes it.
; CHECK:       pushq %rdi
; CHECK:       testb $1,
; CHECK-NEXT:  je .LBB0_2
; CHECK-NEXT: # %bb.1:
; The registers get the inputs of the fill right before it.
; CHECK-NEXT:  movabsq $-3689348814741910324, %rax
; CHECK-NEXT:  movl $1024, %ecx
; CHECK-NEXT:  movq [[KEEP:%[a-z0-9]+]], %rdi
; CHECK-NEXT:  #APP
; CHECK-NEXT:  rep stosb %al, %es:(%rdi)
; CHECK-NEXT:  #NO_APP
; Nothing behind the fill is read from rax, rcx or rdi.
; CHECK-NOT:   {{%r(ax|cx|di),}}
; CHECK-LABEL: .LBB0_2:
; The value that lived across the fill comes from its own register.
; CHECK-NEXT:  movq [[KEEP]], 40(%rsp)
; CHECK-NOT:   {{%r(ax|cx|di),}}
; CHECK:       callq g
; CHECK:       popq %rdi
entry:
  br i1 %c, label %a, label %b
a:
  call { i64, i64, i64 } asm sideeffect "rep stosb", "={rax},={rcx},={rdi},{rax},{rcx},{rdi},~{memory},~{dirflag},~{fpsr},~{flags}"(i64 -3689348814741910324, i64 1024, ptr %buf)
  br label %b
b:
  call void @g(i64 %o, i64 %p, i64 %q, i64 %m, i64 %n, ptr %buf)
  ret void
}
