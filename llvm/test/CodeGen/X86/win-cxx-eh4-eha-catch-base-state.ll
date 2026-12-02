; RUN: llc -O0 -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -O2 -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s

; FrameHandler4 with asynchronous EH (/EHa): every instruction of a catch body
; runs at the base state of the catch, so a cleanup in it never takes that
; state. C++: try { thr(); } catch (...) { g(); D d(1); h(); }: g() and the
; constructor of d are at the base state, h() at the state of ~D; when g()
; threw, unwinding ran ~D of an object not built yet.

; CHECK-LABEL: $ip2state$catch${{[0-9]+}}$f:
; CHECK-NEXT: .byte 6 # NumIPMapEntries
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 4 # StatePlusOne
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 6 # StatePlusOne
; CHECK-NEXT: .byte 15 # IPDelta
; CHECK-NEXT: .long
; CHECK-NEXT: .byte 4 # StatePlusOne
; CHECK-LABEL: $stateUnwindMap$catch${{[0-9]+}}$f:
; CHECK-NEXT: .byte 6 # NumUnwindEntries
; CHECK-COUNT-2: .long ((.Lfh4_uw_{{.*}})*4)+0
; CHECK: .long ((.Lfh4_uw_{{.*}})*4)+{{[13]}}

%struct.D = type { i32 }

declare i32 @__CxxFrameHandler4(...)
declare void @thr()
declare void @g()
declare void @h()
declare ptr @D_ctor(ptr, i32)
declare void @D_dtor(ptr)
declare void @llvm.seh.try.begin()
declare void @llvm.seh.scope.begin()
declare void @llvm.seh.scope.end()

define void @f() personality ptr @__CxxFrameHandler4 {
entry:
  %d = alloca %struct.D, align 4
  invoke void @llvm.seh.try.begin()
          to label %invoke.cont unwind label %catch.dispatch

invoke.cont:
  invoke void @thr()
          to label %try.cont unwind label %catch.dispatch

catch.dispatch:
  %0 = catchswitch within none [label %catch] unwind to caller

catch:
  %1 = catchpad within %0 [ptr null, i32 0, ptr null]
  call void @g() [ "funclet"(token %1) ]
  %call = call ptr @D_ctor(ptr %d, i32 1) [ "funclet"(token %1) ]
  invoke void @llvm.seh.scope.begin() [ "funclet"(token %1) ]
          to label %invoke.cont2 unwind label %ehcleanup

invoke.cont2:
  invoke void @h() [ "funclet"(token %1) ]
          to label %invoke.cont3 unwind label %ehcleanup

invoke.cont3:
  invoke void @llvm.seh.scope.end() [ "funclet"(token %1) ]
          to label %invoke.cont4 unwind label %ehcleanup

invoke.cont4:
  call void @D_dtor(ptr %d) [ "funclet"(token %1) ]
  catchret from %1 to label %try.cont

try.cont:
  ret void

ehcleanup:
  %2 = cleanuppad within %1 []
  call void @D_dtor(ptr %d) [ "funclet"(token %2) ]
  cleanupret from %2 unwind to caller
}

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"eh-asynch", i32 1}
