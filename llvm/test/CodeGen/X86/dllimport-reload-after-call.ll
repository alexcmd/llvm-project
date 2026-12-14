; F155: on x64 COFF the address of a dllimport symbol is read from its IAT slot
; (__imp_<name>), which /delayload rewrites on the first call. cl x64 reads the
; slot again after every call and shares one read only between calls; a direct
; call is `call [__imp_<name>]`. cl x86 keeps the slot value in a register
; across calls (function imports), and so do we.
; RUN: llc -mtriple=x86_64-pc-windows-msvc -O2 < %s | FileCheck %s --check-prefix=X64
; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s --check-prefix=X64O0
; RUN: llc -mtriple=i686-pc-windows-msvc -O2 < %s | FileCheck %s --check-prefix=X86

@before = global ptr null
@after = global ptr null
@vd = external dllimport global i32
@pa = global ptr null
@pb = global ptr null

declare dllimport i32 @dlt_one()
declare void @g()

; before = (fp)dlt_one; r = dlt_one(); after = (fp)dlt_one;
define i32 @repro() {
; X64-LABEL: repro:
; X64:         movq __imp_dlt_one(%rip), [[R1:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R1]], before(%rip)
; X64:         callq
; X64-NOT:     callq
; X64:         movq __imp_dlt_one(%rip), [[R2:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R2]], after(%rip)
; X64O0-LABEL: repro:
; X64O0:         movq __imp_dlt_one(%rip), [[R1:%r[a-z0-9]+]]
; X64O0-NEXT:    movq [[R1]], before(%rip)
; X64O0:         callq
; X64O0-NOT:     callq
; X64O0:         movq __imp_dlt_one(%rip), [[R2:%r[a-z0-9]+]]
; X64O0-NEXT:    movq [[R2]], after(%rip)
; X86-LABEL: _repro:
; X86:         movl __imp__dlt_one, [[R:%e[a-z]+]]
; X86-NEXT:    movl [[R]], _before
; X86-NEXT:    calll *[[R]]
; X86-NEXT:    movl [[R]], _after
  store ptr @dlt_one, ptr @before
  %r = call i32 @dlt_one()
  store ptr @dlt_one, ptr @after
  ret i32 %r
}

; No call between the reads: one load.
define void @nocall() {
; X64-LABEL: nocall:
; X64:         movq __imp_dlt_one(%rip), [[R:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R]], before(%rip)
; X64-NEXT:    movq [[R]], after(%rip)
; X64-NEXT:    retq
  store ptr @dlt_one, ptr @before
  store ptr @dlt_one, ptr @after
  ret void
}

; Call of another function between the reads.
define void @othercall() {
; X64-LABEL: othercall:
; X64:         movq __imp_dlt_one(%rip), [[R1:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R1]], before(%rip)
; X64-NEXT:    callq g
; X64-NEXT:    movq __imp_dlt_one(%rip), [[R2:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R2]], after(%rip)
  store ptr @dlt_one, ptr @before
  call void @g()
  store ptr @dlt_one, ptr @after
  ret void
}

; Two direct calls: the second one reads the slot again (cl: two
; `call [__imp_dlt_one]`).
define i32 @twocalls() {
; X64-LABEL: twocalls:
; X64:         __imp_dlt_one(%rip)
; X64:         callq
; X64-NOT:     callq
; X64:         __imp_dlt_one(%rip)
; X64:         callq
  %a = call i32 @dlt_one()
  %b = call i32 @dlt_one()
  %s = add i32 %a, %b
  ret i32 %s
}

; Direct calls in a loop: the slot is read at every call, not hoisted.
define i32 @callloop(i32 %n) {
; X64-LABEL: callloop:
; X64:         Loop Header
; X64-NOT:     .LBB
; X64:         __imp_dlt_one(%rip)
; X64-NOT:     .LBB
; X64:         callq
entry:
  %c = icmp sgt i32 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i32 [ 0, %entry ], [ %i1, %loop ]
  %s = phi i32 [ 0, %entry ], [ %s1, %loop ]
  %v = call i32 @dlt_one()
  %s1 = add i32 %s, %v
  %i1 = add i32 %i, 1
  %d = icmp eq i32 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  %r = phi i32 [ 0, %entry ], [ %s1, %loop ]
  ret i32 %r
}

; Address stored in a loop with a call: read in the loop, not hoisted.
define void @addrloop(i32 %n) {
; X64-LABEL: addrloop:
; X64:         Loop Header
; X64-NOT:     .LBB
; X64:         movq __imp_dlt_one(%rip), [[R:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R]], before(%rip)
; X64-NEXT:    callq g
entry:
  %c = icmp sgt i32 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i32 [ 0, %entry ], [ %i1, %loop ]
  store ptr @dlt_one, ptr @before
  call void @g()
  %i1 = add i32 %i, 1
  %d = icmp eq i32 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  ret void
}

; Data import: cl x64 and x86 both read the slot again after a call.
define void @data() {
; X64-LABEL: data:
; X64:         movq __imp_vd(%rip), [[R1:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R1]], pa(%rip)
; X64-NEXT:    callq g
; X64-NEXT:    movq __imp_vd(%rip), [[R2:%r[a-z0-9]+]]
; X64-NEXT:    movq [[R2]], pb(%rip)
  store ptr @vd, ptr @pa
  call void @g()
  store ptr @vd, ptr @pb
  ret void
}

; The address reaches a PHI from a block that calls g.
define void @phi(i1 %c) {
; X64-LABEL: phi:
; X64:         callq g
; X64:         movq __imp_dlt_one(%rip), [[R:%r[a-z0-9]+]]
; X64:         movq [[R]], after(%rip)
entry:
  store ptr @dlt_one, ptr @before
  call void @g()
  br i1 %c, label %join, label %other
other:
  call void @g()
  br label %join
join:
  %p = phi ptr [ @dlt_one, %entry ], [ null, %other ]
  store ptr %p, ptr @after
  ret void
}
