; RUN: opt -mtriple=i686-pc-windows-msvc -S -x86-winehstate < %s | FileCheck %s
; RUN: opt -mtriple=i686-pc-windows-msvc -S -passes=x86-winehstate < %s | FileCheck %s
;
; openrt F99: the EH state a nounwind call runs in is the one the control flow
; brings (F82/F91), and two paths met in their nearest common ancestor. When
; one path skips the calls of a scope that is the outer state: in `X d(1); if
; (k) g(0); cf(1);` (cf extern "C": nounwind under /EHsc, X::X and X::~X out of
; line) cf is reached in d's state after g and in the base state around it, so
; it got a store of -1 and a throw from cf skipped ~X (ours 100, cl 14.51 101
; at /Od and /O2, x86 and x64; cl's state of d covers the whole scope of d:
; $ip2state$?f4i@@YAXH@Z: f4i -1, f4i+33 0 (after X::X), f4i+59 -1 (after
; `call cf`)). The merge now keeps the deepest state one of the paths brings
; whose scope end is still ahead on every path: the nounwind destructor call
; that the cleanup of the state also makes.

target datalayout = "e-m:x-p:32:32-i64:64-f80:32-n8:16:32-a:0:32-S32"
target triple = "i686-pc-windows-msvc"

@n = global i32 0

declare void @g(i32)
declare void @ctor(ptr)
declare void @cf(i32)
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler3(...)

; void f4i(int k) { X d(1); if (k) g(0); cf(1); }
define void @merge_skip(i1 %k) personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
merge:
  call void @cf(i32 1) #0
  call void @dtor(ptr %d) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; void f9i(int k) { X d(1); for (int i = 0; i < k; ++i) g(0); cf(1); }
define void @merge_loop(i32 %k) personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br label %header
header:
  %i = phi i32 [ 0, %entry ], [ %inc, %body.cont ]
  %c = icmp slt i32 %i, %k
  br i1 %c, label %body, label %after
body:
  invoke void @g(i32 0)
          to label %body.cont unwind label %cleanup
body.cont:
  %inc = add i32 %i, 1
  br label %header
after:
  call void @cf(i32 1) #0
  call void @dtor(ptr %d) #0
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; void f7i(int k) { X d(1); X e(10); if (k) g(0); cf(1); }  -- states: d 0
; (the constructor of e is its invoke), e 1. cf is reached in 1 and in 0: both
; objects are alive, state 1 (cl 111; before: 0, only ~X(d) ran, 101).
define void @merge_nested(i1 %k) personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  %e = alloca i32, align 4
  call void @ctor(ptr %d)
  invoke void @ctor(ptr %e)
          to label %cont unwind label %cleanup.d
cont:
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup.e
merge:
  call void @cf(i32 1) #0
  call void @dtor(ptr %e) #0
  call void @dtor(ptr %d) #0
  ret void
cleanup.e:
  %cpe = cleanuppad within none []
  call void @dtor(ptr %e) #0 [ "funclet"(token %cpe) ]
  cleanupret from %cpe unwind label %cleanup.d
cleanup.d:
  %cpd = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cpd) ]
  cleanupret from %cpd unwind to caller
}

; One path from the merge returns without the destructor call: the merge is
; not inside the scope of the state, it stays the common ancestor (-1).
define void @merge_leaves(i1 %k, i1 %c) personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  call void @ctor(ptr %d)
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
merge:
  call void @cf(i32 1) #0
  br i1 %c, label %a, label %b
a:
  call void @dtor(ptr %d) #0
  ret void
b:
  ret void
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

; The destructor is inlined (no call marks the end of the scope): no evidence,
; the merge stays the common ancestor (-1). cl: 101 for this shape too.
define void @merge_inlined_dtor(i1 %k) personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  store i32 1, ptr %d
  br i1 %k, label %then, label %merge
then:
  invoke void @g(i32 0)
          to label %merge unwind label %cleanup
merge:
  call void @cf(i32 1) #0
  store volatile i32 1, ptr @n
  ret void
cleanup:
  %cp = cleanuppad within none []
  store volatile i32 1, ptr @n
  cleanupret from %cp unwind to caller
}

attributes #0 = { nounwind }

; CHECK-LABEL: define void @merge_skip(
; CHECK:       then:
; CHECK:         store i32 0, ptr
; CHECK-NEXT:    invoke void @g(i32 0)
; CHECK:       merge:
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 0, ptr
; CHECK-NEXT:    call void @cf(i32 1)
; CHECK-NEXT:    call void @dtor(ptr %d)
; CHECK-NOT:     store i32
; CHECK:         ret void

; The state of d (0) is set in the loop header, before the exit branch, so it
; covers the invoke of g and cf in `after` alike; no store in `after`.
; CHECK-LABEL: define void @merge_loop(
; CHECK:       header:
; CHECK:         store i32 0, ptr
; CHECK-NEXT:    br i1 %c, label %body, label %after
; CHECK:       body.cont:
; CHECK-NOT:     store i32
; CHECK:       after:
; CHECK-NEXT:    call void @cf(i32 1)
; CHECK-NEXT:    call void @dtor(ptr %d)
; CHECK-NOT:     store i32
; CHECK:         ret void

; CHECK-LABEL: define void @merge_nested(
; CHECK:       merge:
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 1, ptr
; CHECK-NEXT:    call void @cf(i32 1)
; CHECK-NEXT:    call void @dtor(ptr %e)

; CHECK-LABEL: define void @merge_leaves(
; CHECK:       merge:
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 -1, ptr
; CHECK-NEXT:    call void @cf(i32 1)

; CHECK-LABEL: define void @merge_inlined_dtor(
; CHECK:       merge:
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 -1, ptr
; CHECK-NEXT:    call void @cf(i32 1)
