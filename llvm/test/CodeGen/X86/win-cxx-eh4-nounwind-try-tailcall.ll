; RUN: llc -mtriple=x86_64-pc-windows-msvc -O2 < %s | FileCheck %s
;
; openrt F90: no tail call of a nounwind call that the control flow reaches in
; a C++ try state. An extern "C" function is nounwind under /EHsc but may still
; throw; `try { g(0); cf(1); } catch (int)` at /O2 became `jmp cf`, the frame
; was gone when cf threw and the program terminated (0xC0000409). cl keeps the
; call in the try and catches (1000), x64 /O2; the nested try (c9) the same.
; After the try (the catchret brings state -1) the tail call stays (c3; cl:
; terminate either way). In c9 the call is reached in the inner try's state
; along the invoke and in the outer try's state along the catchret: the ip2state
; table gives it the outer try's state (the meet), not -1 (it was reset to the
; base state before).

@n = global i32 0
@"??_R0H@8" = external global ptr
@"??_R0N@8" = external global ptr

declare void @g(i32)
declare void @cf(i32) nounwind
declare i32 @__CxxFrameHandler4(...)

; void c2() { try { g(0); cf(1); } catch (int) { n += 1000; } }
define void @c2() personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @g(i32 0)
          to label %invoke.cont unwind label %catch.dispatch
catch.dispatch:
  %0 = catchswitch within none [label %catch] unwind to caller
catch:
  %1 = catchpad within %0 [ptr @"??_R0H@8", i32 0, ptr null]
  %2 = load i32, ptr @n, align 4
  %add = add i32 %2, 1000
  store i32 %add, ptr @n, align 4
  catchret from %1 to label %try.cont
try.cont:
  ret void
invoke.cont:
  tail call void @cf(i32 1) #0
  br label %try.cont
}

; try { try { g(0); } catch (double) { n += 100; } cf(1); } catch (int) { ... }
define void @c9() personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @g(i32 0)
          to label %try.cont unwind label %catch.dispatch
catch.dispatch:
  %0 = catchswitch within none [label %catch] unwind label %catch.dispatch1
catch.dispatch1:
  %1 = catchswitch within none [label %catch2] unwind to caller
catch2:
  %2 = catchpad within %1 [ptr @"??_R0H@8", i32 0, ptr null]
  %3 = load i32, ptr @n, align 4
  %add3 = add i32 %3, 1000
  store i32 %add3, ptr @n, align 4
  catchret from %2 to label %try.cont5
try.cont5:
  ret void
catch:
  %4 = catchpad within %0 [ptr @"??_R0N@8", i32 0, ptr null]
  %5 = load i32, ptr @n, align 4
  %add = add i32 %5, 100
  store i32 %add, ptr @n, align 4
  catchret from %4 to label %try.cont
try.cont:
  tail call void @cf(i32 1) #0
  br label %try.cont5
}

; void c3() { try { g(0); } catch (...) { n += 100; } cf(1); }
define void @c3() personality ptr @__CxxFrameHandler4 {
entry:
  invoke void @g(i32 0)
          to label %try.cont unwind label %catch.dispatch
catch.dispatch:
  %0 = catchswitch within none [label %catch] unwind to caller
catch:
  %1 = catchpad within %0 [ptr null, i32 64, ptr null]
  %2 = load i32, ptr @n, align 4
  %add = add i32 %2, 100
  store i32 %add, ptr @n, align 4
  catchret from %1 to label %try.cont
try.cont:
  tail call void @cf(i32 1) #0
  ret void
}

attributes #0 = { nounwind }

; CHECK-LABEL: c2:
; CHECK:       [[B0:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NOT:   jmp cf
; CHECK:       callq cf
; CHECK-NOT:   TAILCALL
; CHECK-LABEL: $ip2state$c2:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B0]]-.Lfunc_begin0
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $handlerMap$0$c2:

; CHECK-LABEL: c9:
; CHECK:       [[B1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK-NEXT:  nop
; CHECK-NEXT:  [[E1:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NOT:   jmp cf
; CHECK:       callq cf
; CHECK-NOT:   TAILCALL
; CHECK-LABEL: $ip2state$c9:
; CHECK-NEXT:  .byte 4 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B1]]-.Lfunc_begin1
; CHECK-NEXT:  .byte 4 # StatePlusOne
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[E1]]-[[B1]]
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $handlerMap$0$c9:

; CHECK-LABEL: c3:
; CHECK:       [[B2:\.Ltmp[0-9]+]]: # EH_LABEL
; CHECK-NEXT:  xorl %ecx, %ecx
; CHECK-NEXT:  callq g
; CHECK:       jmp cf # TAILCALL
; CHECK-LABEL: $ip2state$c3:
; CHECK-NEXT:  .byte 2 # NumIPMapEntries
; CHECK-NEXT:  .byte 15 # IPDelta
; CHECK-NEXT:  .long [[B2]]-.Lfunc_begin2
; CHECK-NEXT:  .byte 2 # StatePlusOne
; CHECK-NEXT:  $handlerMap$0$c3:
