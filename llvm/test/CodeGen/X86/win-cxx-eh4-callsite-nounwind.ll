; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s
;
; openrt F89: clang marks only the call site of an extern "C" function nounwind
; under /EHsc at /Od (CL-EXTERNC-OD keeps the declaration may-throw so that a
; call inside a try is still an invoke to the catch). The ip2state code looked
; only at the declaration, took the call as may-throw and reset to state -1
; before it, so a throw from @cf skipped the cleanup of the scope. cl keeps the
; call in the scope's cleanup state (`D d(1); g(0); cf(1);` called from a
; catch(...): cl runs ~D, 101; x64 and x86, /Od and /O2). A callee is taken as
; nounwind when every plain call of it in the function is marked nounwind.

declare void @g(i32)
declare void @cf(i32)
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler4(...)

; void c4i() { D d(1); g(0); cf(1); }  -- one entry: @cf stays in state 0.
define void @c4i() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1) #0
  call void @dtor(ptr %d) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; void d2i() { D d(1); g(0); cf(1); g(0); }  -- no reset between the invokes.
define void @between() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1) #0
  invoke void @g(i32 0)
          to label %cont2 unwind label %cleanup
cont2:
  call void @dtor(ptr %d) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; One plain call of @cf is not marked: the declaration decides, reset to -1
; before the first call (unchanged).
define void @mixed() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @cf(i32 1) #0
  call void @cf(i32 2)
  call void @dtor(ptr %d) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; void e1i() { { D d(1); g(0); } cf(1); }  -- the destructor call on the
; normal path ends d's scope: @cf runs in state -1 (cl 101, ~D runs once).
define void @scope_end() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @dtor(ptr %d) #0
  call void @cf(i32 1) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

attributes #0 = { nounwind }

; CHECK-LABEL: c4i:
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  .Ltmp{{[0-9]+}}: # EH_LABEL
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$c4i:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B0]]-.Lfunc_begin0
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$c4i:

; CHECK-LABEL: between:
; CHECK:       [[B1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK:       callq cf
; CHECK:       callq g
; CHECK-LABEL: $ip2state$between:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B1]]-.Lfunc_begin1
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$between:

; CHECK-LABEL: mixed:
; CHECK:       [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq cf
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$mixed:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B2]]-.Lfunc_begin2
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E2]]-[[B2]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$mixed:

; CHECK-LABEL: scope_end:
; CHECK:       [[B3:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E3:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK:       callq dtor
; CHECK:       callq cf
; CHECK-LABEL: $ip2state$scope_end:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B3]]-.Lfunc_begin3
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E3]]-[[B3]]
; CHECK-NEXT:  .byte 0 # StatePlusOne
; CHECK-NEXT:  $stateUnwindMap$scope_end:
