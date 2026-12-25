; ML64.EXE writes no code for IRET, IRETD and IRETQ either in a PROC FRAME with
; parameters or LOCALs, which only /ml64-bugcompat reproduces.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefixes=CHECK,IRET
; RUN: llvm-ml64 /nologo /c /ml64-encoding /ml64-bugcompat /Fo %t.bug.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.bug.obj | FileCheck %s

.code
f1 PROC FRAME a1:qword
 .endprolog
 nop
 iretq
f1 ENDP
f2 PROC FRAME a1:qword
 .endprolog
 nop
 iretd
f2 ENDP
f3 PROC FRAME
 LOCAL x:dword
 .endprolog
 nop
 iret
f3 ENDP
f4 PROC FRAME
 .endprolog
 nop
 iretq
f4 ENDP
g PROC
 nop
 ret
g ENDP
END

; CHECK:      <f1>:
; CHECK-NEXT: nop
; IRET-NEXT:  iretq
; CHECK-EMPTY:
; CHECK:      <f2>:
; CHECK-NEXT: nop
; IRET-NEXT:  iretd
; CHECK-EMPTY:
; CHECK:      <f3>:
; CHECK-NEXT: nop
; IRET-NEXT:  iret
; CHECK-EMPTY:
; CHECK:      <f4>:
; CHECK-NEXT: nop
; CHECK-NEXT: iretq
; CHECK-EMPTY:
; CHECK:      <g>:
; CHECK-NEXT: nop
; CHECK-NEXT: ret
