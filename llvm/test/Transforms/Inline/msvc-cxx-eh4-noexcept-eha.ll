; RUN: opt -passes=always-inline -S < %s | FileCheck %s

; /EHa (eh-asynch): the state of plain code comes from llvm.seh.scope.begin/end
; invokes. An inlined FH4 noexcept callee unwinds to the caller's terminate
; pad; its body is wrapped in a scope of that pad (begin at the body's entry,
; end before its return), so the code after the inlined call is back in the
; call site's state. Before, the last scope.end of the body (a member
; destructor's cleanup, now unwinding to the terminate pad) left the caller in
; the terminate state: an exception from the next call terminated the program.

declare i32 @__CxxFrameHandler4(...)
declare void @may_throw()
declare void @destroy()
declare void @llvm.seh.scope.begin()
declare void @llvm.seh.scope.end()

define internal void @dtor() #0 personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @llvm.seh.scope.begin()
          to label %body unwind label %cleanup
body:
  call void @may_throw()
  invoke void @llvm.seh.scope.end()
          to label %done unwind label %cleanup
done:
  call void @destroy()
  ret void
cleanup:
  %p = cleanuppad within none []
  call void @destroy() [ "funclet"(token %p) ]
  cleanupret from %p unwind to caller
}

; CHECK-LABEL: define void @caller()
; CHECK-NEXT: entry:
; CHECK-NEXT: invoke void @llvm.seh.scope.begin()
; CHECK-NEXT: to label %{{.*}} unwind label %[[TERM:fh4.noexcept.terminate]]
; CHECK: invoke void @llvm.seh.scope.begin()
; CHECK-NEXT: to label %{{.*}} unwind label %[[CLEANUP:[^ ]+]]
; CHECK: invoke void @destroy()
; CHECK-NEXT: to label %{{.*}} unwind label %[[TERM]]
; CHECK: invoke void @llvm.seh.scope.end()
; CHECK-NEXT: to label %[[EXIT:[^ ]+]] unwind label %[[TERM]]
; CHECK: [[CLEANUP]]:
; CHECK: cleanupret from %{{.*}} unwind label %[[TERM]]
; CHECK: [[EXIT]]:
; CHECK-NEXT: call void @may_throw()
; CHECK-NEXT: ret void
; CHECK: [[TERM]]:
; CHECK-NEXT: cleanuppad within none []
; CHECK-NEXT: call void @__std_terminate()
define void @caller() {
entry:
  call void @dtor()
  call void @may_throw()
  ret void
}

attributes #0 = { alwaysinline "msvc-cxx-eh4-noexcept" }

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"eh-asynch", i32 1}
