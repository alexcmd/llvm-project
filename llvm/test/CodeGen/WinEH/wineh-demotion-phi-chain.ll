; RUN: opt -mtriple=x86_64-pc-windows-msvc -S -passes=win-eh-prepare < %s | FileCheck %s
; RUN: opt -mtriple=i686-pc-windows-msvc -S -passes=win-eh-prepare < %s | FileCheck %s

; A value built in a catch handler that rethrows into the next handler
; (C++: try { try { throw; } catch (...) { acc = f(); throw; } }
;       catch (...) { try { g(); } catch (...) {} } return acc;):
; the PHI %acc2 of the inner catchswitch takes the PHI %acc1 of the outer one
; through the catchpad %h2. Both PHIs are demoted; the store for %acc2 in %h2
; has to store the value of %acc1 (a reload of its slot), not %acc1 itself,
; which is removed (poison: the value was lost at -O1/-O2).

declare i32 @__CxxFrameHandler3(...)
declare void @_CxxThrowException(ptr, ptr)
declare i32 @f()
declare i32 @g()

; CHECK-LABEL: define i32 @rethrow_value(
; CHECK-DAG: %acc1.wineh.spillslot = alloca i32
; CHECK-DAG: %acc2.wineh.spillslot = alloca i32
; CHECK: rethrow:
; CHECK-NEXT: store i32 %v, ptr %acc1.wineh.spillslot
; CHECK: h2:
; CHECK-NEXT: %cp2 = catchpad within %cs2
; CHECK-NEXT: [[RELOAD:%.*]] = load i32, ptr %acc1.wineh.spillslot
; CHECK-NEXT: store i32 [[RELOAD]], ptr %acc2.wineh.spillslot
; CHECK-NEXT: invoke i32 @g()
; CHECK-NOT: poison
; CHECK: ret i32
define i32 @rethrow_value() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @_CxxThrowException(ptr null, ptr null)
          to label %unreach unwind label %cs1.bb

cs1.bb:
  %cs1 = catchswitch within none [label %h1] unwind label %cs2.bb

h1:
  %cp1 = catchpad within %cs1 [ptr null, i32 64, ptr null]
  %v = invoke i32 @f() [ "funclet"(token %cp1) ]
          to label %rethrow unwind label %cs2.bb

rethrow:
  invoke void @_CxxThrowException(ptr null, ptr null) [ "funclet"(token %cp1) ]
          to label %unreach unwind label %cs2.bb

cs2.bb:
  %acc1 = phi i32 [ 0, %cs1.bb ], [ 0, %h1 ], [ %v, %rethrow ]
  %cs2 = catchswitch within none [label %h2] unwind to caller

h2:
  %cp2 = catchpad within %cs2 [ptr null, i32 64, ptr null]
  %w = invoke i32 @g() [ "funclet"(token %cp2) ]
          to label %h2.ok unwind label %cs3.bb

h2.ok:
  %sum = add i32 %w, %acc1
  catchret from %cp2 to label %exit

cs3.bb:
  %acc2 = phi i32 [ %acc1, %h2 ]
  %cs3 = catchswitch within %cp2 [label %h3] unwind to caller

h3:
  %cp3 = catchpad within %cs3 [ptr null, i32 64, ptr null]
  catchret from %cp3 to label %h3.cont

h3.cont:
  catchret from %cp2 to label %exit

exit:
  %r = phi i32 [ %sum, %h2.ok ], [ %acc2, %h3.cont ]
  ret i32 %r

unreach:
  unreachable
}
