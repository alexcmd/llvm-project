; openrt F153: a cleanup that ends in a noreturn call keeps its cleanupret
; through WinEHPrepare, so the try map still covers the invoke that unwinds
; into the cleanup and the catch handler is emitted (cl: the handler is found
; in phase 1, unwinding runs the cleanup, an exception leaving it terminates).
; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s

declare void @th(i32)
declare void @throw2() noreturn
declare i32 @__CxxFrameHandler3(...)

define void @f() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @th(i32 1)
          to label %exit unwind label %ehcleanup

ehcleanup:
  %cp = cleanuppad within none []
  call void @throw2() [ "funclet"(token %cp) ]
  cleanupret from %cp unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller

catch:
  %pad = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %pad to label %exit

exit:
  ret void
}

; CHECK-LABEL: f:
; CHECK: "?dtor${{[0-9]+}}@?0?f@4HA":
; CHECK: callq throw2
; CHECK: "?catch${{[0-9]+}}@?0?f@4HA":
; CHECK-LABEL: $cppxdata$f:
; CHECK-NEXT: .long 429065506 # MagicNumber
; CHECK-NEXT: .long 3 # MaxState
; CHECK-NEXT: .long $stateUnwindMap$f@IMGREL # UnwindMap
; CHECK-NEXT: .long 1 # NumTryBlocks
; CHECK-NEXT: .long $tryMap$f@IMGREL # TryBlockMap
; CHECK-LABEL: $tryMap$f:
; CHECK-NEXT: .long 0 # TryLow
; CHECK-NEXT: .long 1 # TryHigh
; CHECK-NEXT: .long 2 # CatchHigh
; CHECK-NEXT: .long 1 # NumCatches
; CHECK-NEXT: .long $handlerMap$0$f@IMGREL # HandlerArray
; CHECK-LABEL: $handlerMap$0$f:
; CHECK-NEXT: .long 64 # Adjectives
; CHECK-NEXT: .long 0 # Type
; CHECK-NEXT: .long 0 # CatchObjOffset
; CHECK-NEXT: .long "?catch${{[0-9]+}}@?0?f@4HA"@IMGREL # Handler
