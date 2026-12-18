; RUN: opt -mtriple=i386-pc-windows-msvc -S -passes=x86-winehstate < %s | FileCheck %s

; openrt I-51: C++ try/catch under /EHa (-fasync-exceptions) on x86. A fault
; has no call of its own to carry a state, so the state of every try region
; is stored at its llvm.seh.try.begin, the enclosing state at its
; llvm.seh.try.end, and the enclosing state at the start of the block a catch
; returns to, as for __try (wineh-seh-async-try-states.ll). Stores are not
; hoisted into predecessors. cl x86 /EHa (observed):
;   int r = 0;
;   try { try { r += *p; } catch (...) { r += 10; } r += *p; }
;   catch (...) { r += 20; }
; returns 30 for p == nullptr; we died with an access violation in the
; inner try (no state) and, after the inner catch, ran the second *p in the
; inner try's state.

; CHECK-LABEL: define {{.*}} @"?e2@@YAHPAH@Z"
; CHECK: store i32 0, ptr
; CHECK-NEXT: invoke void @llvm.seh.try.begin()
; CHECK-NEXT: to label %invoke.cont unwind label %catch.dispatch7
; CHECK: invoke.cont:
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 1, ptr
; CHECK-NEXT: invoke void @llvm.seh.try.begin()
; CHECK: invoke.cont1:
; CHECK-NEXT: load i32, ptr %p
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 0, ptr
; CHECK-NEXT: invoke void @llvm.seh.try.end()
; CHECK: try.cont:
; CHECK-NEXT: phi i32
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 0, ptr
; CHECK-NEXT: load i32, ptr %p
; CHECK-NEXT: add i32
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 -1, ptr
; CHECK-NEXT: invoke void @llvm.seh.try.end()

target datalayout = "e-m:x-p:32:32-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32-a:0:32-S32"
target triple = "i386-pc-windows-msvc19.44.35229"

define dso_local noundef i32 @"?e2@@YAHPAH@Z"(ptr noundef readonly %p) personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @llvm.seh.try.begin()
          to label %invoke.cont unwind label %catch.dispatch7

invoke.cont:
  invoke void @llvm.seh.try.begin()
          to label %invoke.cont1 unwind label %catch.dispatch

invoke.cont1:
  %0 = load i32, ptr %p, align 4
  invoke void @llvm.seh.try.end()
          to label %try.cont unwind label %catch.dispatch

catch.dispatch:
  %r.0 = phi i32 [ %0, %invoke.cont1 ], [ 0, %invoke.cont ]
  %1 = catchswitch within none [label %catch] unwind label %catch.dispatch7

catch:
  %2 = catchpad within %1 [ptr null, i32 0, ptr null]
  %add3 = add i32 %r.0, 10
  invoke void @llvm.seh.scope.end() [ "funclet"(token %2) ]
          to label %invoke.cont4 unwind label %catch.dispatch7

invoke.cont4:
  catchret from %2 to label %try.cont

try.cont:
  %r.1 = phi i32 [ %0, %invoke.cont1 ], [ %add3, %invoke.cont4 ]
  %3 = load i32, ptr %p, align 4
  %add5 = add i32 %3, %r.1
  invoke void @llvm.seh.try.end()
          to label %try.cont11 unwind label %catch.dispatch7

catch.dispatch7:
  %r.2 = phi i32 [ %add5, %try.cont ], [ %r.0, %catch.dispatch ], [ %add3, %catch ], [ 0, %entry ]
  %4 = catchswitch within none [label %catch8] unwind to caller

catch8:
  %5 = catchpad within %4 [ptr null, i32 0, ptr null]
  %add9 = add i32 %r.2, 20
  catchret from %5 to label %try.cont11

try.cont11:
  %r.3 = phi i32 [ %add5, %try.cont ], [ %add9, %catch8 ]
  ret i32 %r.3
}

declare dso_local void @llvm.seh.try.begin()
declare dso_local void @llvm.seh.try.end()
declare dso_local void @llvm.seh.scope.end()
declare dso_local i32 @__CxxFrameHandler3(...)

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"eh-asynch", i32 1}
