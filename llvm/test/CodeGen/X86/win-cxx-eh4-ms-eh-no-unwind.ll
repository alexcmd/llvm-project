; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s

; clang -fms-eh-no-unwind (cl without /EH) marks a function with C++ handlers
; "ms-eh-no-unwind": its catch (...) takes structured exceptions too, so the
; FuncInfo has no synchronous flag: EHFlags 0 (FrameHandler3) and no bit 5 in
; the FuncInfo4 header (FrameHandler4). Without the attribute both are set.

declare i32 @__CxxFrameHandler4(...)
declare void @bad()

define i32 @fh4_no_unwind() #0 personality ptr @__CxxFrameHandler4 {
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

define i32 @fh4_sync() personality ptr @__CxxFrameHandler4 {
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


; FuncInfo4 header: bit 3 (try map), bit 4 (IP map), bit 5 (synchronous) only
; without "ms-eh-no-unwind".
; CHECK-LABEL: $cppxdata$fh4_no_unwind:
; CHECK-NEXT: .byte 24 # FuncInfo4Header
; CHECK-LABEL: $cppxdata$fh4_sync:
; CHECK-NEXT: .byte 56 # FuncInfo4Header

attributes #0 = { "ms-eh-no-unwind" }
