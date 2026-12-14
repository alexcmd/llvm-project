; openrt F153: under the MSVC C++ personality the unwind chain of a cleanup is
; part of the try map the personality searches in phase 1. A cleanup that ends
; in a noreturn call (an inlined throwing destructor) must keep its cleanupret,
; or the catchswitch it unwinds to is deleted and the exception that started
; the unwinding finds no handler (cl: handler found, cleanup runs, terminate).
; RUN: opt -passes=simplifycfg -S < %s | FileCheck %s

target triple = "x86_64-pc-windows-msvc"

declare void @th(i32)
declare void @throw2() noreturn
declare void @g(i32) nounwind
declare i32 @__CxxFrameHandler3(...)
declare i32 @__C_specific_handler(...)

; The cleanupret after the noreturn call stays, so does the catchswitch.
; CHECK-LABEL: define void @noreturn_then_cleanupret(
; CHECK: [[CP:%.*]] = cleanuppad within none []
; CHECK-NEXT: call void @throw2() [ "funclet"(token [[CP]]) ]
; CHECK-NEXT: cleanupret from [[CP]] unwind label %[[DISPATCH:.*]]
; CHECK: [[DISPATCH]]:
; CHECK-NEXT: catchswitch within none [label %catch] unwind to caller
; CHECK: catchpad
define void @noreturn_then_cleanupret() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @th(i32 1)
          to label %exit unwind label %ehcleanup

ehcleanup:
  %cp = cleanuppad within none []
  call void @throw2() [ "funclet"(token %cp) ]
  cleanupret from %cp unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller

catch:
  %pad = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %pad to label %exit

exit:
  ret void
}

; The shape after inlining a throwing destructor into the cleanup: the
; cleanupret is in a dead block. It moves to the 'unreachable' after the
; noreturn call of the funclet; the PHI of the destination gets the new edge.
; CHECK-LABEL: define void @dead_cleanupret(
; CHECK: [[CP:%.*]] = cleanuppad within none []
; CHECK-NEXT: call void @throw2() [ "funclet"(token [[CP]]) ]
; SimplifyCFG may then fold the second cleanup into the first (the call of g
; after the noreturn call is dead); what matters is the unwind chain to the
; catchswitch.
; CHECK: cleanupret from [[CP]] unwind label %dispatch
; CHECK: catchswitch within none [label %catch] unwind to caller
define void @dead_cleanupret() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @th(i32 1)
          to label %exit unwind label %ehcleanup

ehcleanup:
  %cp = cleanuppad within none []
  call void @throw2() [ "funclet"(token %cp) ]
  unreachable

dtor.exit:
  cleanupret from %cp unwind label %ehcleanup2

ehcleanup2:
  %v = phi i32 [ 7, %dtor.exit ]
  %cp2 = cleanuppad within none []
  call void @g(i32 %v) [ "funclet"(token %cp2) ]
  cleanupret from %cp2 unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller

catch:
  %pad = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %pad to label %exit

exit:
  ret void
}

; Nothing to keep: the cleanup unwinds to the caller.
; CHECK-LABEL: define void @to_caller(
; CHECK: call void @throw2() [ "funclet"(token %cp) ]
; CHECK-NEXT: unreachable
define void @to_caller() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @th(i32 1)
          to label %exit unwind label %ehcleanup

ehcleanup:
  %cp = cleanuppad within none []
  call void @throw2() [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller

exit:
  ret void
}

; Other personalities are unchanged.
; CHECK-LABEL: define void @seh(
; CHECK: call void @throw2() [ "funclet"(token %cp) ]
; CHECK-NEXT: unreachable
; CHECK-NOT: catchswitch
; CHECK: }
define void @seh() personality ptr @__C_specific_handler {
entry:
  invoke void @th(i32 1)
          to label %exit unwind label %ehcleanup

ehcleanup:
  %cp = cleanuppad within none []
  call void @throw2() [ "funclet"(token %cp) ]
  cleanupret from %cp unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller

catch:
  %pad = catchpad within %cs [ptr null]
  catchret from %pad to label %exit

exit:
  ret void
}
