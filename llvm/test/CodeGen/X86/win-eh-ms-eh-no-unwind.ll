; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s

; clang -fms-eh-no-unwind (cl without /EH) marks a function with C++ handlers
; "ms-eh-no-unwind": its catch (...) takes structured exceptions too, so the
; FuncInfo has no synchronous flag: EHFlags 0 (FrameHandler3) and no bit 5 in
; the FuncInfo4 header (FrameHandler4). Without the attribute both are set.

declare i32 @__CxxFrameHandler3(...)
declare i32 @__CxxFrameHandler4(...)
declare void @bad()

define i32 @fh3_no_unwind() #0 personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @bad()
          to label %done unwind label %dispatch
dispatch:
  %cs = catchswitch within none [label %handler] unwind to caller
handler:
  %cp = catchpad within %cs [ptr null, i32 0, ptr null]
  catchret from %cp to label %caught
caught:
  ret i32 -1
done:
  ret i32 0
}

define i32 @fh3_sync() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @bad()
          to label %done unwind label %dispatch
dispatch:
  %cs = catchswitch within none [label %handler] unwind to caller
handler:
  %cp = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %cp to label %caught
caught:
  ret i32 -1
done:
  ret i32 0
}

; CHECK-LABEL: {{L__ehtable\$fh3_no_unwind|"?\$cppxdata\$fh3_no_unwind"?}}:
; CHECK: .long 429065506 # MagicNumber
; CHECK: .long 0 # EHFlags
; CHECK-LABEL: {{L__ehtable\$fh3_sync|"?\$cppxdata\$fh3_sync"?}}:
; CHECK: .long 429065506 # MagicNumber
; CHECK: .long 1 # EHFlags

attributes #0 = { "ms-eh-no-unwind" }
