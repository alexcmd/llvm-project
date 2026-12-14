; RUN: llc < %s -mtriple=x86_64-pc-windows-msvc | FileCheck %s

; The filter function of an SEH __except is named only by the scope table; the
; personality routine calls it without a guard check. As MSVC, do not list it
; in the guard function table. A function whose address really escapes is
; still listed.

; CHECK:     .section .gfids$y
; CHECK-NOT: .symidx "?filt$0@0@f@@"
; CHECK:     .symidx escapes
; CHECK-NOT: .symidx "?filt$0@0@f@@"

@fp = dso_local global ptr @escapes, align 8

define dso_local void @escapes() {
entry:
  ret void
}

define dso_local i32 @f() personality ptr @__C_specific_handler {
entry:
  invoke void @may_throw()
          to label %cont unwind label %catch.dispatch

cont:
  ret i32 0

catch.dispatch:
  %cs = catchswitch within none [label %except] unwind to caller

except:
  %cp = catchpad within %cs [ptr @"?filt$0@0@f@@"]
  catchret from %cp to label %out

out:
  ret i32 1
}

define internal i32 @"?filt$0@0@f@@"(ptr %exception_pointers, ptr %frame_pointer) {
entry:
  ret i32 1
}

declare dso_local void @may_throw()
declare dso_local i32 @__C_specific_handler(...)

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"cfguard", i32 2}
