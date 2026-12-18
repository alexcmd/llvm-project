; PROC FRAME with parameters or LOCALs: the prologue is that of the source. For
; RET ML64.EXE writes no code then, which /ml64-bugcompat reproduces.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefixes=CHECK,RET
; RUN: llvm-ml64 /nologo /c /ml64-encoding /ml64-bugcompat /Fo %t.bug.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.bug.obj | FileCheck %s

.code
f PROC FRAME a1:dword
 LOCAL x:dword
 push rbp
 .pushreg rbp
 mov rbp, rsp
 .setframe rbp, 0
 .endprolog
 mov eax, a1
 mov x, eax
 leave
 ret
f ENDP
g PROC
 nop
 ret
g ENDP
END

; CHECK:      <f>:
; CHECK-NEXT: push rbp
; CHECK-NEXT: mov rbp, rsp
; CHECK-NEXT: mov eax, dword ptr [rbp + 0x10]
; CHECK-NEXT: mov dword ptr [rbp - 0x4], eax
; CHECK-NEXT: leave
; RET-NEXT:   ret
; CHECK-EMPTY:
; CHECK:      <g>:
; CHECK-NEXT: nop
; CHECK-NEXT: ret
