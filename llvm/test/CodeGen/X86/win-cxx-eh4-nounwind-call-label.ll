; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s
;
; openrt F100: an ip2state entry starts at a label, and nounwind calls had
; none. A state change at a nounwind call was placed at the end label of the
; invoke laid out before it, so it also covered the nounwind calls between that
; invoke and the call: in `{ X d(1); g(0); cf(1); } ch(0);` (cf, ch extern "C":
; nounwind under /EHsc, ~X out of line) the reset to -1 for ch started right
; after g and a throw from cf skipped ~X (ours 100, cl 101 at /Od and /O2,
; FH4 and /d2FH4-). cl 14.51 ends d's state after cf:
;   $ip2state$?f2i@@YAXXZ: f2i -1, f2i+29 0 (after X::X), f2i+47 -1 (the nop
;   after `call cf`, before the argument of X::~X).
; The state now ends at a label after the last nounwind call that ran in it
; (the destructor call that ends the scope is left out), with a nop that keeps
; the return address of that call before the label.

declare void @g(i32)
declare void @mt(i32)
declare void @cf(i32) nounwind
declare void @ch(i32) nounwind
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler4(...)

; void f2i() { { X d(1); g(0); cf(1); } ch(0); }
define void @scope_then_call() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  call void @ch(i32 0)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; { X d(1); g(0); cf(1); } mt(0);  -- the reset before a call that may throw
; starts after cf too, and it is kept (the call after it unwinds to the
; caller).
define void @scope_then_maythrow() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  call void @mt(i32 0)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; The block of cf is reached in d's state (from %cont) but laid out after a
; block that left the scope and ran ch in the null state: there is no invoke
; end label to start from, the state starts at a label before the call and
; ends after it. (Before: cf stayed in state -1.)
define void @state_after_base(i1 %c) personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  br i1 %c, label %early, label %late
early:
  call void @dtor(ptr %d)
  call void @ch(i32 0)
  ret void
late:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; CHECK-LABEL: scope_then_call:
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK:       callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[P0:\.Ltmp[0-9]+]]:
; CHECK:       callq dtor
; CHECK:       callq ch
; CHECK-LABEL: $ip2state$scope_then_call:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B0]]-.Lfunc_begin0
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[P0]]-[[B0]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$scope_then_call:

; CHECK-LABEL: scope_then_maythrow:
; CHECK:       [[B1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK:       callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[P1:\.Ltmp[0-9]+]]:
; CHECK:       callq dtor
; CHECK:       callq mt
; CHECK-LABEL: $ip2state$scope_then_maythrow:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B1]]-.Lfunc_begin1
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[P1]]-[[B1]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$scope_then_maythrow:

; CHECK-LABEL: state_after_base:
; CHECK:       [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       # %early
; CHECK:       callq dtor
; CHECK:       callq ch
; CHECK:       # %late
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  [[S2:\.Ltmp[0-9]+]]:
; CHECK-NEXT:  callq cf
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}:
; CHECK:       callq dtor
; CHECK-LABEL: $ip2state$state_after_base:
; CHECK-NEXT:  .byte 6 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B2]]-.Lfunc_begin2
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E2]]-[[B2]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[S2]]-[[E2]]
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$state_after_base:
