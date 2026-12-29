; RUN: llc -mtriple=i686-pc-windows-msvc -O2 < %s | FileCheck %s

; openrt I-51 G1: x86 async __try (the clang-cl default). A fault anywhere in
; the __try reaches the handler with only %ebp and %esp restored by
; _except_handler3/4, so
; - values live into the EH pad come from memory (the loop counter was kept in
;   %ecx across the handler and the loop never ended),
; - %ebx, %esi and %edi are saved in the prologue for the caller, as cl does.
;
; int t5(int *p) {
;   int r = 0;
;   for (int i = 0; i < 3; ++i) { __try { r += *p; } __except (1) { r += 5; } }
;   return r;
; }

target datalayout = "e-m:x-p:32:32-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32-a:0:32-S32"
target triple = "i686-pc-windows-msvc"

define i32 @t5(ptr %p) #0 personality ptr @_except_handler3 {
entry:
  %p.addr = alloca ptr, align 4
  %r = alloca i32, align 4
  store ptr %p, ptr %p.addr, align 4
  store i32 0, ptr %r, align 4
  br label %loop

exit:
  ret i32 %rr

loop:
  %i = phi i32 [ 0, %entry ], [ %i.next, %latch ]
  invoke void @llvm.seh.try.begin()
          to label %body unwind label %cs

body:
  %pp = load volatile ptr, ptr %p.addr, align 4
  %v = load volatile i32, ptr %pp, align 4
  %r0 = load volatile i32, ptr %r, align 4
  %r1 = add i32 %r0, %v
  store volatile i32 %r1, ptr %r, align 4
  invoke void @llvm.seh.try.end()
          to label %latch unwind label %cs

cs:
  %s = catchswitch within none [label %catch] unwind to caller

catch:
  %cp = catchpad within %s [ptr @filt]
  catchret from %cp to label %handler

handler:
  %r2 = load i32, ptr %r, align 4
  %r3 = add i32 %r2, 5
  store i32 %r3, ptr %r, align 4
  br label %latch

latch:
  %rr = phi i32 [ %r1, %body ], [ %r3, %handler ]
  %i.next = add nuw nsw i32 %i, 1
  %c = icmp eq i32 %i.next, 3
  br i1 %c, label %exit, label %loop
}

define internal i32 @filt() {
  ret i32 1
}

declare i32 @_except_handler3(...)
declare void @llvm.seh.try.begin()
declare void @llvm.seh.try.end()

attributes #0 = { "seh-async-try" }

; CHECK-LABEL: _t5:
; CHECK: pushl %ebp
; CHECK-NEXT: movl %esp, %ebp
; CHECK-NEXT: pushl %ebx
; CHECK-NEXT: pushl %edi
; CHECK-NEXT: pushl %esi
; The loop counter comes back from its spill slot before it is tested: a
; register the runtime did not restore is not trusted after the __except.
; CHECK: movl -{{[0-9]+}}(%ebp), %e{{[a-z]+}}{{.*}}Reload
; CHECK-NEXT: decl %e{{[a-z]+}}
; CHECK-NEXT: jne
; The __except continuation restores %esp and %ebp as the handler left them.
; CHECK: $ehgcr_{{[0-9_]+}}:
; CHECK-NEXT: movl -{{[0-9]+}}(%ebp), %esp
; CHECK-NEXT: addl ${{[0-9]+}}, %ebp
