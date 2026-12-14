; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s
;
; openrt F98: the FH3 ip2state table (/d2FH4-) keeps the reset at the end of a
; range, and it sat at the end label of the last invoke. A nounwind call after
; that invoke is reached in the invoke's state but ran in the base state: a
; throw from cf (extern "C": nounwind under /EHsc) skipped ~D in `D d(1);
; g(0); cf(1);` (ours 100, cl 14.51 101) and terminated in `try { g(0); cf(1);
; } catch (int)` and in the nested try (cl catches: 1000). cl's table resets
; at the nop after `call cf`:
;   $ip2state$?f8i@@YAXXZ: f8i -1, f8i+29 0, f8i+47 -1.
; The reset now starts at a label after the last nounwind call that ran in the
; state; the destructor call that ends the scope is left out.

declare void @g(i32)
declare void @cf(i32) nounwind
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler3(...)

; void c4i() { D d(1); g(0); cf(1); }
define void @c4i() personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; void c2() { try { g(0); cf(1); } catch (...) { } }
define void @c2() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @g(i32 0)
          to label %cont unwind label %cs
cont:
  call void @cf(i32 1)
  br label %exit
exit:
  ret void
cs:
  %sw = catchswitch within none [label %catch] unwind to caller
catch:
  %p = catchpad within %sw [ptr null, i32 64, ptr null]
  catchret from %p to label %exit
}

; void c9() { try { try { g(0); } catch (...) { } cf(1); } catch (...) { } }
; States: outer try 0, inner try 1. cf is reached in state 1 along the invoke
; and in state 0 along the inner catchret: state 0 from the invoke's end label
; (F90), now up to the label after cf (before: the final reset replaced that
; entry and cf ran in -1).
define void @c9() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @g(i32 0)
          to label %try.cont unwind label %cs.inner
try.cont:
  call void @cf(i32 1)
  br label %exit
exit:
  ret void
cs.inner:
  %s1 = catchswitch within none [label %catch.inner] unwind label %cs.outer
catch.inner:
  %p1 = catchpad within %s1 [ptr null, i32 64, ptr null]
  catchret from %p1 to label %try.cont
cs.outer:
  %s2 = catchswitch within none [label %catch.outer] unwind to caller
catch.outer:
  %p2 = catchpad within %s2 [ptr null, i32 64, ptr null]
  catchret from %p2 to label %exit
}

; void e1i() { { D d(1); g(0); } cf(1); }  -- the destructor call ends the
; scope: the reset stays at the invoke's end label, cf runs in -1 (unchanged).
define void @scope_end() personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @dtor(ptr %d)
  call void @cf(i32 1)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; CHECK-LABEL: c4i:
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK:       callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[P0:\.Ltmp[0-9]+]]:
; CHECK:       callq dtor
; CHECK:       $ip2state$c4i:
; CHECK-NEXT:  .long .Lfunc_begin0@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B0]]@IMGREL # IP
; CHECK-NEXT:  .long 0 # ToState
; CHECK-NEXT:  .long [[P0]]@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState

; CHECK-LABEL: c2:
; CHECK:       [[B1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK:       callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[P1:\.Ltmp[0-9]+]]:
; CHECK:       $ip2state$c2:
; CHECK-NEXT:  .long .Lfunc_begin1@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B1]]@IMGREL # IP
; CHECK-NEXT:  .long 0 # ToState
; CHECK-NEXT:  .long [[P1]]@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState

; CHECK-LABEL: c9:
; CHECK:       [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[P2:\.Ltmp[0-9]+]]:
; CHECK:       $ip2state$c9:
; CHECK-NEXT:  .long .Lfunc_begin2@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B2]]@IMGREL # IP
; CHECK-NEXT:  .long 1 # ToState
; CHECK-NEXT:  .long [[E2]]@IMGREL # IP
; CHECK-NEXT:  .long 0 # ToState
; CHECK-NEXT:  .long [[P2]]@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState

; CHECK-LABEL: scope_end:
; CHECK:       [[B3:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E3:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq dtor
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq cf
; CHECK:       $ip2state$scope_end:
; CHECK-NEXT:  .long .Lfunc_begin3@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B3]]@IMGREL # IP
; CHECK-NEXT:  .long 0 # ToState
; CHECK-NEXT:  .long [[E3]]@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
