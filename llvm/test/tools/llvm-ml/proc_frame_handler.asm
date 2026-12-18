; PROC FRAME:handler: ML64.EXE 14.51 names the handler in the unwind
; information, for exceptions and for the termination (flags 3).

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-readobj --unwind -r %t.obj | FileCheck %s

; CHECK:      Section ({{[0-9]+}}) .xdata {
; CHECK-NEXT:   0x8 IMAGE_REL_AMD64_ADDR32NB hh
; CHECK:      Flags [ (0x3)
; CHECK-NEXT:   ExceptionHandler (0x1)
; CHECK-NEXT:   TerminateHandler (0x2)
; CHECK:      UnwindCodes [
; CHECK-NEXT:   0x01: PUSH_NONVOL reg=RBX
; CHECK-NEXT: ]
; CHECK-NEXT: Handler: hh

extern hh:proc
.code
f proc frame:hh
 push rbx
 .pushreg rbx
 .endprolog
 pop rbx
 ret
f endp
end
