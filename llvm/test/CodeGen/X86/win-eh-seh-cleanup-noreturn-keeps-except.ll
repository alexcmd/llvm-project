; openrt F162: an SEH __finally (cleanuppad) whose body ends in a noreturn invoke has no cleanupret; its unwind
; edge lives only on the invoke. The cleanup must still get the enclosing __except as parent state, else the
; scope table drops the __except from the __try range and the exception goes unhandled (cl calls the filter).
; Reference: the same IR with a returning @fin and a cleanupret gives this table.
; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s --check-prefix=X64
; RUN: sed -e s/__C_specific_handler/_except_handler3/g %s | llc -mtriple=i686-pc-windows-msvc | FileCheck %s --check-prefix=X86

declare i32 @__C_specific_handler(...)
declare void @f()
declare void @fin() noreturn

define i32 @main() personality ptr @__C_specific_handler {
entry:
  invoke void @f()
          to label %cont unwind label %ehcleanup

cont:
  invoke void @fin()
          to label %cont.unreachable unwind label %catch.dispatch

cont.unreachable:
  unreachable

catch.dispatch:
  %cs = catchswitch within none [label %__except.ret] unwind to caller

__except.ret:
  %cp = catchpad within %cs [ptr @filt]
  catchret from %cp to label %__except

__except:
  ret i32 1

ehcleanup:
  %pad = cleanuppad within none []
  invoke void @fin() [ "funclet"(token %pad) ]
          to label %ehcleanup.unreachable unwind label %catch.dispatch

ehcleanup.unreachable:
  unreachable
}

define internal i32 @filt(ptr %ep, ptr %fp) {
  ret i32 1
}

; The call to @f is covered by the __finally and then by the __except.
; X64-LABEL: main:
; X64: .seh_handlerdata
; X64: .Llsda_begin0:
; X64-NEXT: .long [[B:.Ltmp[0-9]+]]@IMGREL
; X64-NEXT: .long [[E:.Ltmp[0-9]+]]@IMGREL
; X64-NEXT: .long "?dtor${{[0-9]+}}@?0?main@4HA"@IMGREL
; X64-NEXT: .long 0
; X64-NEXT: .long [[B]]@IMGREL
; X64-NEXT: .long [[E]]@IMGREL
; X64-NEXT: .long filt@IMGREL
; X64-NEXT: .long .LBB0_{{[0-9]+}}@IMGREL

; State 1 (__finally) unwinds to state 0 (__except), not to -1.
; X86-LABEL: L__ehtable$main:
; X86-NEXT: .long -1
; X86-NEXT: .long _filt
; X86-NEXT: .long LBB0_{{[0-9]+}}
; X86-NEXT: .long 0
; X86-NEXT: .long 0
; X86-NEXT: .long "?dtor${{[0-9]+}}@?0?main@4HA"
