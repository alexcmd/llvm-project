; RUN: opt -mtriple=i686-pc-windows-msvc -S -passes=x86-winehstate < %s | FileCheck %s

; openrt I-51 G1: x86 async __try (-fms-seh-async-try, the clang-cl default):
; - llvm.seh.try.end stores the state that encloses the scope it closes, so a
;   fault after an inner __try but inside the outer one reaches the outer
;   handler (before: the inner state stayed, the inner handler ran);
; - the block a catchret returns to starts with that enclosing state, so a
;   fault there before any call is not seen by the handled scope again;
; - no state store is hoisted from a successor into its predecessor (it put
;   -1 at the end of inner.handler, and the load of after.inner ran outside
;   the outer __try).
;
; int t3(int *p) {
;   int r = 0;
;   __try { __try { r = 1; } __except (1) { r = 10; } r += *p; }
;   __except (1) { r += 30; }
;   return r;
; }

target datalayout = "e-m:x-p:32:32-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32-a:0:32-S32"
target triple = "i686-pc-windows-msvc"

define i32 @t3(ptr %p) #0 personality ptr @_except_handler3 {
entry:
  %p.addr = alloca ptr, align 4
  %r = alloca i32, align 4
  store ptr %p, ptr %p.addr, align 4
  store i32 0, ptr %r, align 4
  invoke void @llvm.seh.try.begin()
          to label %outer.body unwind label %outer.cs
; CHECK-LABEL: define i32 @t3(
; CHECK: store i32 0, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: invoke void @llvm.seh.try.begin()
; CHECK-NEXT: to label %outer.body unwind label %outer.cs

outer.body:
  invoke void @llvm.seh.try.begin()
          to label %inner.body unwind label %inner.cs
; CHECK: outer.body:
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 1, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: invoke void @llvm.seh.try.begin()

inner.body:
  store volatile i32 1, ptr %r, align 4
  invoke void @llvm.seh.try.end()
          to label %after.inner unwind label %inner.cs
; CHECK: inner.body:
; CHECK-NEXT: store volatile i32 1, ptr %r, align 4
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 0, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: invoke void @llvm.seh.try.end()

inner.cs:
  %cs1 = catchswitch within none [label %inner.catch] unwind label %outer.cs

inner.catch:
  %cp1 = catchpad within %cs1 [ptr @filt]
  catchret from %cp1 to label %inner.handler

inner.handler:
  store volatile i32 10, ptr %r, align 4
  br label %after.inner
; CHECK: inner.handler:
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 0, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: store volatile i32 10, ptr %r, align 4
; CHECK-NEXT: br label %after.inner

after.inner:
  %pp = load volatile ptr, ptr %p.addr, align 4
  %v = load volatile i32, ptr %pp, align 4
  %r0 = load volatile i32, ptr %r, align 4
  %r1 = add i32 %r0, %v
  store volatile i32 %r1, ptr %r, align 4
  invoke void @llvm.seh.try.end()
          to label %done unwind label %outer.cs
; CHECK: after.inner:
; CHECK-NOT: store i32 1, ptr
; CHECK: store volatile i32 %r1, ptr %r, align 4
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 -1, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: invoke void @llvm.seh.try.end()

outer.cs:
  %cs0 = catchswitch within none [label %outer.catch] unwind to caller

outer.catch:
  %cp0 = catchpad within %cs0 [ptr @filt]
  catchret from %cp0 to label %outer.handler

outer.handler:
  %r2 = load i32, ptr %r, align 4
  %r3 = add i32 %r2, 30
  store i32 %r3, ptr %r, align 4
  br label %done
; CHECK: outer.handler:
; CHECK-NEXT: getelementptr
; CHECK-NEXT: store i32 -1, ptr %{{[0-9]+}}, align 4
; CHECK-NEXT: %r2 = load i32, ptr %r, align 4

done:
  %res = load i32, ptr %r, align 4
  ret i32 %res
}

define internal i32 @filt() {
  ret i32 1
}

declare i32 @_except_handler3(...)
declare void @llvm.seh.try.begin()
declare void @llvm.seh.try.end()

attributes #0 = { "seh-async-try" }
