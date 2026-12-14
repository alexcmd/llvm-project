; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s
;
; openrt F99, x64 table: at a merge the EH state of a nounwind call was the
; nearest common ancestor of the states the paths bring. `X d(1); if (k) g(0);
; cf(1);` (cf extern "C": nounwind under /EHsc; X::X, X::~X out of line): cf is
; reached in d's state after g and in the null state around it, so the table
; reset to -1 before cf and a throw from cf skipped ~X (ours 100, cl 14.51 101,
; /Od and /O2). cl: $ip2state$?f4i@@YAXH@Z: f4i -1, f4i+33 0 (after X::X),
; f4i+59 -1 (after `call cf`). The merge now keeps the deepest state one of the
; paths brings whose scope end (the nounwind destructor call the cleanup of
; the state also makes) is still ahead on every path.

declare void @g(i32)
declare void @ctor(ptr)
declare void @cf(i32) nounwind
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler4(...)

; void f4i(int k) { X d(1); if (k) g(0); cf(1); }  -- one entry: d's state
; from g on, no reset before cf.
define void @merge_skip(i1 %k) personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
merge:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; The same with the merge block laid out before the invoke: the layout reaches
; cf in the null state, the state starts at a label before the call (F100).
define void @merge_first(i1 %k) personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br i1 %k, label %then, label %merge
merge:
  call void @cf(i32 1)
  call void @dtor(ptr %d)
  ret void
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; One path from the merge returns without the destructor call: the merge is
; not inside the scope, cf stays in the null state (reset before it).
define void @merge_leaves(i1 %k, i1 %c) personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
merge:
  call void @cf(i32 1)
  br i1 %c, label %a, label %b
a:
  call void @dtor(ptr %d)
  ret void
b:
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; CHECK-LABEL: merge_skip:
; CHECK:       callq ctor
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$merge_skip:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B0]]-.Lfunc_begin0
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$merge_skip:

; CHECK-LABEL: merge_first:
; CHECK:       callq ctor
; CHECK:       # %merge
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  [[S1:\.Ltmp[0-9]+]]:
; CHECK-NEXT:  callq cf
; CHECK-NEXT:  nop
; CHECK:       callq dtor
; CHECK:       callq g
; CHECK-LABEL: $ip2state$merge_first:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[S1]]-.Lfunc_begin1
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$merge_first:

; CHECK-LABEL: merge_leaves:
; CHECK:       [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$merge_leaves:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B2]]-.Lfunc_begin2
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E2]]-[[B2]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$merge_leaves:
