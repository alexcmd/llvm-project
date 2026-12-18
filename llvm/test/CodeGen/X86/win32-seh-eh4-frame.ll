; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s

; openrt I-51 G2: _except_handler4 takes the cookie offsets of its scope table
; from the frame pointer it derives from the registration node (the end of the
; node), and checks [FP+EHCookieOffset] ^ (FP+EHCookieXOROffset) and
; [FP+GSCookieOffset] ^ (FP+GSCookieXOROffset) against __security_cookie.
; Callee-saved pushes put the node below %ebp (node at -36, size 24, FP =
; %ebp - 12): the EH guard is FP xor cookie and its offset is FP-relative
; (-40 - -12 = -28). Before, the table said -40 and the guard held %ebp xor
; cookie, and the runtime failed the check (0xC0000409). The stack protector
; skips funclet-EH functions, so the GS fields stay -2 / 0.

declare void @ext(ptr)
declare i32 @_except_handler4(...)

define internal i32 @filt() {
  ret i32 1
}

define i32 @gs_and_eh(i32 %i) sspreq personality ptr @_except_handler4 {
entry:
  %buf = alloca [64 x i8], align 1
  call void @ext(ptr %buf)
  invoke void @ext(ptr %buf)
      to label %cont unwind label %lpad
cont:
  %p = getelementptr inbounds [64 x i8], ptr %buf, i32 0, i32 %i
  %v = load i8, ptr %p
  %r = sext i8 %v to i32
  ret i32 %r
lpad:
  %cs = catchswitch within none [label %catch] unwind to caller
catch:
  %cp = catchpad within %cs [ptr @filt]
  catchret from %cp to label %ret1
ret1:
  ret i32 -1
}

; CHECK-LABEL: _gs_and_eh:
; CHECK: pushl %ebp
; CHECK-NEXT: movl %esp, %ebp
; CHECK-NEXT: pushl %ebx
; CHECK-NEXT: pushl %edi
; CHECK-NEXT: pushl %esi
; CHECK-DAG: movl %esp, -36(%ebp)
; CHECK-DAG: leal -12(%ebp), %[[g:[^ ,]*]]
; CHECK-DAG: xorl {{.*}}, %[[g]]
; CHECK-DAG: movl %[[g]], -40(%ebp)
; CHECK: movl $__except_handler4, -24(%ebp)
; CHECK: $ehgcr_{{[0-9_]+}}:
; CHECK-NEXT: movl -24(%ebp), %esp
; CHECK-NEXT: addl $12, %ebp

; CHECK-LABEL: L__ehtable$gs_and_eh:
; CHECK-NEXT: .long -2 # GSCookieOffset
; CHECK-NEXT: .long 0 # GSCookieXOROffset
; CHECK-NEXT: .long -28 # EHCookieOffset
; CHECK-NEXT: .long 0 # EHCookieXOROffset
; CHECK-NEXT: .long -2 # ToState
; CHECK-NEXT: .long _filt # FilterFunction
