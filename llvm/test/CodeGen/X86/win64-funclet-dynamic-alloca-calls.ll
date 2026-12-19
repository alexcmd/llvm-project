; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s

; A function with a dynamic alloca has no reserved call frame, so its own body
; brackets each call with 'sub/add rsp'. A Win64 C++ EH funclet must not do so:
; its unwind info describes only the prologue and it has no frame register, so
; an RSP change in the funclet body makes the unwinder miss the return address
; when the callee throws (throw or rethrow inside a catch: 0xC0000005). The
; funclet prologue already reserves the largest outgoing call frame.

declare void @f(ptr)
declare void @g5(i32, i32, i32, i32, i32)
declare void @_CxxThrowException(ptr, ptr)
declare i32 @__CxxFrameHandler3(...)
declare i32 @__CxxFrameHandler4(...)

; try { try { f(); } catch (...) { throw; } } catch (...) {}
define void @rethrow3(i64 %n) personality ptr @__CxxFrameHandler3 {
entry:
  %a = alloca i8, i64 %n
  invoke void @f(ptr %a)
          to label %exit unwind label %cs.inner

cs.inner:
  %csi = catchswitch within none [label %catch.inner] unwind label %cs.outer

catch.inner:
  %cpi = catchpad within %csi [ptr null, i32 64, ptr null]
  invoke void @_CxxThrowException(ptr null, ptr null) [ "funclet"(token %cpi) ]
          to label %unreach unwind label %cs.outer

cs.outer:
  %cso = catchswitch within none [label %catch.outer] unwind to caller

catch.outer:
  %cpo = catchpad within %cso [ptr null, i32 64, ptr null]
  catchret from %cpo to label %exit

exit:
  ret void

unreach:
  unreachable
}

; The parent keeps its per-call adjustment around the invoke of f.
; CHECK-LABEL: rethrow3:
; CHECK:       .seh_setframe %rbp,
; CHECK:       subq $32, %rsp
; CHECK-NEXT:  callq f
; CHECK-NEXT:  addq $32, %rsp

; The catch funclet that rethrows: no SP change after the prologue.
; CHECK-LABEL: "?catch$2@?0?rethrow3@4HA":
; CHECK:       .seh_stackalloc 32
; CHECK-NEXT:  leaq 16(%rdx), %rbp
; CHECK-NEXT:  .seh_endprologue
; CHECK-NOT:   %rsp
; CHECK:       callq _CxxThrowException
; CHECK-NOT:   %rsp
; CHECK:       int3

; Same with the compact (FH4) personality.
define void @rethrow4(i64 %n) personality ptr @__CxxFrameHandler4 {
entry:
  %a = alloca i8, i64 %n
  invoke void @f(ptr %a)
          to label %exit unwind label %cs.inner

cs.inner:
  %csi = catchswitch within none [label %catch.inner] unwind label %cs.outer

catch.inner:
  %cpi = catchpad within %csi [ptr null, i32 64, ptr null]
  invoke void @_CxxThrowException(ptr null, ptr null) [ "funclet"(token %cpi) ]
          to label %unreach unwind label %cs.outer

cs.outer:
  %cso = catchswitch within none [label %catch.outer] unwind to caller

catch.outer:
  %cpo = catchpad within %cso [ptr null, i32 64, ptr null]
  catchret from %cpo to label %exit

exit:
  ret void

unreach:
  unreachable
}

; CHECK-LABEL: "?catch$2@?0?rethrow4@4HA":
; CHECK:       .seh_stackalloc 32
; CHECK-NEXT:  leaq 16(%rdx), %rbp
; CHECK-NEXT:  .seh_endprologue
; CHECK-NOT:   %rsp
; CHECK:       callq _CxxThrowException
; CHECK-NOT:   %rsp
; CHECK:       int3

; A cleanup funclet calling with a stack argument: the fifth argument is stored
; into the area the funclet prologue reserved (max call frame 40, rounded to 48).
define void @cleanup_args(i64 %n) personality ptr @__CxxFrameHandler3 {
entry:
  %a = alloca i8, i64 %n
  invoke void @f(ptr %a)
          to label %exit unwind label %cleanup

cleanup:
  %cp = cleanuppad within none []
  call void @g5(i32 1, i32 2, i32 3, i32 4, i32 5) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller

exit:
  ret void
}

; CHECK-LABEL: "?dtor$2@?0?cleanup_args@4HA":
; CHECK:       .seh_stackalloc 48
; CHECK-NEXT:  leaq 16(%rdx), %rbp
; CHECK-NEXT:  .seh_endprologue
; CHECK-NOT:   subq {{.*}}%rsp
; CHECK:       movl $5, 32(%rsp)
; CHECK-NOT:   subq {{.*}}%rsp
; CHECK:       callq g5
; CHECK-NEXT:  nop
; CHECK-NEXT:  .seh_startepilogue
; CHECK-NEXT:  addq $48, %rsp
