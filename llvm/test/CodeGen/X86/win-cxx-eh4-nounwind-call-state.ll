; RUN: llc -mtriple=x86_64-pc-windows-msvc -O2 < %s | FileCheck %s
;
; openrt F82: a call to a nounwind function takes the EH state that reaches it
; along the control flow, not the state of the invoke laid out before it. The
; shape is main of D:\tmp\ort\f64\w\t1a.cpp at /O2: an inlined try (invoke @g)
; and, on another path from the entry, an inlined call to an extern "C" @cf
; (nounwind under /EHsc) whose own try was deleted. Layout puts the @cf block
; after the invoke; without a reset ip2state kept @cf in the try state and a
; throw from @cf ran the unrelated catch(...) and resumed in the wrong code.
; cl: the call runs in state -1 (throw -> terminate). A nounwind call that the
; flow reaches in the invoke's own state keeps it (cl catches there too).

@n = global i32 0

declare void @g(i32)
declare void @cf(i32) nounwind
declare i32 @__CxxFrameHandler3(...)
declare i32 @__CxxFrameHandler4(...)

; FH4: the @cf path starts at the entry (state -1).
define void @other_path_fh4(i32 %t) personality ptr @__CxxFrameHandler4 {
entry:
  %c = icmp eq i32 %t, 1
  br i1 %c, label %try, label %other
try:
  invoke void @g(i32 1)
          to label %cont unwind label %cs
cont:
  store volatile i32 1, ptr @n
  br label %exit
other:
  call void @cf(i32 1)
  store volatile i32 2, ptr @n
  br label %exit
cs:
  %sw = catchswitch within none [label %catch] unwind to caller
catch:
  %cp = catchpad within %sw [ptr null, i32 64, ptr null]
  catchret from %cp to label %exit
exit:
  store volatile i32 3, ptr @n
  ret void
}

; FH3: the t1 shape with a second try after the @cf block (ef, t2, t3 inlined).
define void @between_tries_fh3(i32 %t) personality ptr @__CxxFrameHandler3 {
entry:
  switch i32 %t, label %exit [
    i32 1, label %try1
    i32 2, label %other
    i32 3, label %try2
  ]
try1:
  invoke void @g(i32 1)
          to label %cont1 unwind label %cs1
cont1:
  store volatile i32 1, ptr @n
  br label %exit
other:
  call void @cf(i32 1)
  store volatile i32 2, ptr @n
  br label %exit
try2:
  invoke void @g(i32 1)
          to label %cont2 unwind label %cs2
cont2:
  store volatile i32 4, ptr @n
  br label %exit
cs1:
  %sw1 = catchswitch within none [label %catch1] unwind to caller
catch1:
  %cp1 = catchpad within %sw1 [ptr null, i32 64, ptr null]
  catchret from %cp1 to label %exit
cs2:
  %sw2 = catchswitch within none [label %catch2] unwind to caller
catch2:
  %cp2 = catchpad within %sw2 [ptr @n, i32 0, ptr null]
  catchret from %cp2 to label %exit
exit:
  store volatile i32 3, ptr @n
  ret void
}

; try { g(0); cf(1); g(0); } catch (int): @cf is reached only in the try state
; and keeps it (one ip2state entry for the whole try).
define void @same_state(i32 %t) personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @g(i32 0)
          to label %c1 unwind label %cs
c1:
  call void @cf(i32 1)
  invoke void @g(i32 0)
          to label %exit unwind label %cs
cs:
  %sw = catchswitch within none [label %catch] unwind to caller
catch:
  %cp = catchpad within %sw [ptr null, i32 64, ptr null]
  catchret from %cp to label %exit
exit:
  store volatile i32 3, ptr @n
  ret void
}

; try { g(0); } catch (...) {} cf(1);  -- the catchret brings state -1, so
; the call after the try is not in the try state.
define void @after_try(i32 %t) personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @g(i32 0)
          to label %exit unwind label %cs
cs:
  %sw = catchswitch within none [label %catch] unwind to caller
catch:
  %cp = catchpad within %sw [ptr null, i32 64, ptr null]
  catchret from %cp to label %exit
exit:
  call void @cf(i32 1)
  store volatile i32 3, ptr @n
  ret void
}

; A nounwind tail call leaves the frame first: no reset.
define void @tail(i32 %t) personality ptr @__CxxFrameHandler4 {
entry:
  %c = icmp eq i32 %t, 1
  br i1 %c, label %try, label %other
try:
  invoke void @g(i32 1)
          to label %cont unwind label %cs
cont:
  store volatile i32 1, ptr @n
  ret void
other:
  tail call void @cf(i32 1)
  ret void
cs:
  %sw = catchswitch within none [label %catch] unwind to caller
catch:
  %cp = catchpad within %sw [ptr null, i32 64, ptr null]
  catchret from %cp to label %exit
exit:
  ret void
}

; CHECK-LABEL: other_path_fh4:
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       # %other
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq cf
; CHECK-LABEL: $ip2state$other_path_fh4:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B0]]-.Lfunc_begin0
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E0]]-[[B0]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $handlerMap

; CHECK-LABEL: between_tries_fh3:
; CHECK:       [[B1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       # %other
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq cf
; CHECK:       # %try2
; CHECK-NEXT:  [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-LABEL: $ip2state$between_tries_fh3:
; CHECK-NEXT:  .long .Lfunc_begin1@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B1]]@IMGREL # IP
; CHECK-NEXT:  .long 0 # ToState
; CHECK-NEXT:  .long [[E1]]@IMGREL # IP
; CHECK-NEXT:  .long -1 # ToState
; CHECK-NEXT:  .long [[B2]]@IMGREL # IP
; CHECK-NEXT:  .long 2 # ToState

; CHECK-LABEL: same_state:
; CHECK:       [[B3:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK-NEXT:  # %bb.1:
; CHECK-NEXT:  movl $1, %ecx
; CHECK-NEXT:  callq cf
; CHECK-LABEL: $ip2state$same_state:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B3]]-.Lfunc_begin2
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $handlerMap

; CHECK-LABEL: after_try:
; CHECK:       [[B4:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E4:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$after_try:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B4]]-.Lfunc_begin3
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E4]]-[[B4]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $handlerMap

; CHECK-LABEL: tail:
; CHECK:       jmp cf # TAILCALL
; CHECK-LABEL: $ip2state$tail:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long .Ltmp{{[0-9]+}}-.Lfunc_begin4
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $handlerMap
