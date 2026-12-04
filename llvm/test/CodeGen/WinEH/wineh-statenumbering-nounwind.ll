; RUN: opt -mtriple=i686-pc-windows-msvc -S -x86-winehstate < %s | FileCheck %s
; RUN: opt -mtriple=i686-pc-windows-msvc -S -passes=x86-winehstate < %s | FileCheck %s
;
; openrt F91: a nounwind call runs in the EH state the control flow brings
; (the F82 rule of the x64 ip2state table). x86 had no state store before a
; nounwind call, so after a try the state variable kept the try's state:
; `try { D d(1); g(0); } catch (...) {} D e(10); cf(1);` with cf extern "C"
; (nounwind under /EHsc) ran cf in the cleanup state inside the try, and a
; throw from cf destroyed d again and re-entered the catch (ours 1102). cl /Od
; stores -1 at the end of the try (1001). A nounwind call reached in the state
; that is already stored needs no store.

target datalayout = "e-m:x-p:32:32-i64:64-f80:32-n8:16:32-a:0:32-S32"
target triple = "i686-pc-windows-msvc"

@n = global i32 0

declare void @g(i32)
declare void @cf(i32)
declare void @dtor(ptr) nounwind
declare i32 @__CxxFrameHandler3(...)

; void c7() { try { D d(1); g(0); } catch (...) { n += 100; } D e(10); cf(1); }
; States: try 0, cleanup of d 1 (inside the try), catch 2.
define void @c7() personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
  %e = alloca i32, align 4
  invoke void @g(i32 0)
          to label %cont unwind label %cleanup
cont:
  call void @dtor(ptr %d) #0
  br label %try.cont
cleanup:
  %cp = cleanuppad within none []
  call void @dtor(ptr %d) #0 [ "funclet"(token %cp) ]
  cleanupret from %cp unwind label %catch.dispatch
catch.dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller
catch:
  %c = catchpad within %cs [ptr null, i32 64, ptr null]
  store volatile i32 100, ptr @n
  catchret from %c to label %try.cont
try.cont:
  call void @cf(i32 1) #0
  call void @dtor(ptr %e) #0
  ret void
}

; try { g(0); cf(1); g(1); } catch (...) {}  -- cf is reached in the try's
; state, which is stored already: no store before it.
define void @same_state() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @g(i32 0)
          to label %cont unwind label %catch.dispatch
cont:
  call void @cf(i32 1) #0
  invoke void @g(i32 1)
          to label %exit unwind label %catch.dispatch
catch.dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller
catch:
  %c = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %c to label %exit
exit:
  ret void
}

; void e1i() { { D d(1); g(0); } cf(1); }  -- the destructor call on the
; normal path ends d's scope (state 0 -> -1): store -1 before @cf (cl /Od 101,
; ours 102 before: ~D ran twice).
define void @scope_end() personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca i32, align 4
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

; CHECK-LABEL: define void @c7(
; CHECK:       entry:
; CHECK:         store i32 1, ptr
; CHECK-NEXT:    invoke void @g(i32 0)
; CHECK:       cont:
; CHECK-NEXT:    call void @dtor(ptr %d)
; CHECK-NEXT:    br label %try.cont
; CHECK:       try.cont:
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 -1, ptr
; CHECK-NEXT:    call void @cf(i32 1)
; CHECK-NEXT:    call void @dtor(ptr %e)
; CHECK-NOT:     store i32
; CHECK:         ret void

; CHECK-LABEL: define void @same_state(
; CHECK:       entry:
; CHECK:         store i32 0, ptr
; CHECK-NEXT:    invoke void @g(i32 0)
; CHECK:       cont:
; CHECK-NEXT:    call void @cf(i32 1)
; CHECK-NEXT:    invoke void @g(i32 1)

; CHECK-LABEL: define void @scope_end(
; CHECK:       entry:
; CHECK:         store i32 0, ptr
; CHECK-NEXT:    invoke void @g(i32 0)
; CHECK:       cont:
; CHECK-NEXT:    call void @dtor(ptr %d)
; CHECK-NEXT:    getelementptr
; CHECK-NEXT:    store i32 -1, ptr
; CHECK-NEXT:    call void @cf(i32 1)
