; RUN: opt -passes=inline -S < %s | FileCheck %s
; A caller that inlines a C++ handler compiled with clang -fms-eh-no-unwind
; (cl without /EH) owns its catchpad; it takes "ms-eh-no-unwind" too, so that
; catch (...) still takes structured exceptions (EHFlags / FuncInfo4 header).

target triple = "x86_64-pc-windows-msvc"

declare i32 @bad(i32)
declare i32 @__CxxFrameHandler3(...)

define linkonce_odr i32 @guard(i32 %k) #0 personality ptr @__CxxFrameHandler3 {
entry:
  %r = invoke i32 @bad(i32 %k)
          to label %done unwind label %dispatch
dispatch:
  %cs = catchswitch within none [label %handler] unwind to caller
handler:
  %cp = catchpad within %cs [ptr null, i32 0, ptr null]
  catchret from %cp to label %caught
caught:
  ret i32 -1
done:
  ret i32 %r
}

; CHECK-LABEL: define i32 @caller(
; CHECK-SAME: #[[ATTR:[0-9]+]]
; CHECK: catchpad within
define i32 @caller(i32 %k) {
  %r = call i32 @guard(i32 %k)
  ret i32 %r
}

; A caller that inlines a function without it stays as it is.
; CHECK-LABEL: define i32 @plain_caller(
; CHECK-SAME: #[[PLAIN:[0-9]+]]
define i32 @plain_caller(i32 %k) #1 {
  %r = call i32 @plain(i32 %k)
  ret i32 %r
}

define linkonce_odr i32 @plain(i32 %k) {
  %r = add i32 %k, 1
  ret i32 %r
}

attributes #0 = { "ms-eh-no-unwind" }
attributes #1 = { "frame-pointer"="all" }

; CHECK: attributes #[[ATTR]] = { "ms-eh-no-unwind" }
; CHECK: attributes #[[PLAIN]] = { "frame-pointer"="all" }
