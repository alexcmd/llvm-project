; RUN: llc -O0 -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -O2 -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s

; FrameHandler4: a nested try or cleanup in a catch handler takes the base
; state of the catch only when no call of the catch body unwinds out of the
; catch at that state. Otherwise the call outside the nested try was caught by
; the nested catch (...) again (an endless loop when it rethrows), or unwinding
; ran the destructor of an object not built yet.

declare i32 @__CxxFrameHandler4(...)
declare void @thr()
declare void @g()
declare void @h()
declare void @dtor(ptr)

; try { thr(); } catch (...) { g(); try { h(); } catch (...) {} thr(); }
; inside an outer try/catch (...).
; CHECK-LABEL: $ip2state$catch${{[0-9]+}}$nested_try_after_call:
; CHECK-NEXT: .byte 6 # NumIPMapEntries
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 6 # StatePlusOne
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 8 # StatePlusOne
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 6 # StatePlusOne
; CHECK-LABEL: $tryMap$catch${{[0-9]+}}$nested_try_after_call:
; CHECK-NEXT: .byte 2 # NumTryBlocks
; CHECK-NEXT: .byte 6 # TryLow
; CHECK-NEXT: .byte 6 # TryHigh
; CHECK-NEXT: .byte 8 # CatchHigh
define void @nested_try_after_call() personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @thr()
          to label %exit unwind label %cs1.bb
cs1.bb:
  %cs1 = catchswitch within none [label %h1] unwind label %outer.bb
h1:
  %cp1 = catchpad within %cs1 [ptr null, i32 0, ptr null]
  invoke void @g() [ "funclet"(token %cp1) ]
          to label %h1.try unwind label %outer.bb
h1.try:
  invoke void @h() [ "funclet"(token %cp1) ]
          to label %h1.after unwind label %cs2.bb
cs2.bb:
  %cs2 = catchswitch within %cp1 [label %h2] unwind label %outer.bb
h2:
  %cp2 = catchpad within %cs2 [ptr null, i32 0, ptr null]
  catchret from %cp2 to label %h1.after
h1.after:
  invoke void @thr() [ "funclet"(token %cp1) ]
          to label %h1.ret unwind label %outer.bb
h1.ret:
  catchret from %cp1 to label %exit
outer.bb:
  %cs3 = catchswitch within none [label %h3] unwind to caller
h3:
  %cp3 = catchpad within %cs3 [ptr null, i32 0, ptr null]
  catchret from %cp3 to label %exit
exit:
  ret void
}

; try { thr(); } catch (...) { thr(); D d; thr(); } inside an outer
; try/catch (...): the first call is at the base state, the destructor of d at
; its own state.
; CHECK-LABEL: $ip2state$catch${{[0-9]+}}$cleanup_after_call:
; CHECK-NEXT: .byte 6 # NumIPMapEntries
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 6 # StatePlusOne
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 8 # StatePlusOne
; CHECK-LABEL: $stateUnwindMap$catch${{[0-9]+}}$cleanup_after_call:
; CHECK-NEXT: .byte 8 # NumUnwindEntries
; CHECK-COUNT-3: .long ((.Lfh4_uw_{{.*}})*4)+0
; CHECK: .long ((.Lfh4_uw_{{.*}})*4)+3
; CHECK-NEXT: .long "?dtor${{[0-9]+}}@?0?cleanup_after_call@4HA"@IMGREL # UnwindAction
define void @cleanup_after_call() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca i32
  invoke void @thr()
          to label %exit unwind label %cs1.bb
cs1.bb:
  %cs1 = catchswitch within none [label %h1] unwind label %outer.bb
h1:
  %cp1 = catchpad within %cs1 [ptr null, i32 0, ptr null]
  invoke void @thr() [ "funclet"(token %cp1) ]
          to label %h1.obj unwind label %outer.bb
h1.obj:
  invoke void @thr() [ "funclet"(token %cp1) ]
          to label %h1.ret unwind label %cl.bb
cl.bb:
  %cl = cleanuppad within %cp1 []
  call void @dtor(ptr %d) [ "funclet"(token %cl) ]
  cleanupret from %cl unwind label %outer.bb
h1.ret:
  call void @dtor(ptr %d) [ "funclet"(token %cp1) ]
  catchret from %cp1 to label %exit
outer.bb:
  %cs3 = catchswitch within none [label %h3] unwind to caller
h3:
  %cp3 = catchpad within %cs3 [ptr null, i32 0, ptr null]
  catchret from %cp3 to label %exit
exit:
  ret void
}
