; RUN: llc -mtriple=i686-pc-windows-msvc < %s > %t.s
; RUN: FileCheck %s < %t.s
; RUN: FileCheck %s --check-prefix=GS < %t.s

; openrt I-51 G2: _except_handler4 takes the cookie offsets of its scope table
; from the frame pointer it derives from the registration node (the end of the
; node), and checks [FP+EHCookieOffset] ^ (FP+EHCookieXOROffset) and
; [FP+GSCookieOffset] ^ (FP+GSCookieXOROffset) against __security_cookie.
; Callee-saved pushes put the node below %ebp (node at -36, size 24, FP =
; %ebp - 12): the EH guard is FP xor cookie and its offset is FP-relative
; (-40 - -12 = -28). Before, the table said -40 and the guard held %ebp xor
; cookie, and the runtime failed the check (0xC0000409).
; openrt I-51: the stack protector now covers x86 __try functions (it skipped
; every funclet personality), as cl /GS does: the cookie slot holds
; __security_cookie xor %ebp, so the GS fields are the slot and %ebp relative
; to the node end (cl x86, a 64-byte buffer: GS -0x1C / 0 with its node at
; the end of the frame). Offsets are checked relative to the node: the
; protector slot and the buffer come before it.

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
; CHECK-DAG: movl %esp, [[#%d,NODE:]](%ebp)
; CHECK-DAG: leal [[#%d,NODE+24]](%ebp), %{{[a-z]+}}
; CHECK: movl $__except_handler4, [[#%d,NODE+12]](%ebp)
; The GS check compares the cookie in line; the call is in the block of the mismatch.
; CHECK: movl -16(%ebp), %{{[a-z]+}}
; CHECK-NEXT: xorl %ebp, %{{[a-z]+}}
; CHECK: cmpl %{{[a-z]+}}, %{{[a-z]+}}
; CHECK-NEXT: jne {{LBB[0-9_]+}}
; CHECK: $ehgcr_{{[0-9_]+}}:
; CHECK-NEXT: movl -24(%ebp), %esp
; CHECK-NEXT: addl $[[#%d,0-NODE-24]], %ebp

; CHECK-LABEL: L__ehtable$gs_and_eh:
; CHECK-NEXT: .long {{-?[0-9]+}} # GSCookieOffset
; CHECK-NEXT: .long [[#%d,0-NODE-24]] # GSCookieXOROffset
; CHECK-NEXT: .long {{-[0-9]+}} # EHCookieOffset
; CHECK-NEXT: .long 0 # EHCookieXOROffset
; CHECK-NEXT: .long -2 # ToState
; CHECK-NEXT: .long _filt # FilterFunction

; The cookie: __security_cookie xor %ebp in its slot; the table gives the slot
; and %ebp relative to the node end, which $ehgcr adds back to %ebp.
; GS-LABEL: _gs_and_eh:
; GS: xorl %ebp, %[[C:e[a-z]+]]
; GS: movl %[[C]], [[#%d,SLOT:]](%ebp)
; GS: $ehgcr_{{[0-9_]+}}:
; GS-NEXT: movl -24(%ebp), %esp
; GS-NEXT: addl $[[#%d,ADJ:]], %ebp
; GS-LABEL: L__ehtable$gs_and_eh:
; GS-NEXT: .long [[#%d,SLOT+ADJ]] # GSCookieOffset
; GS-NEXT: .long [[#%d,ADJ]] # GSCookieXOROffset
