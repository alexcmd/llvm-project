; A prefix, and the instruction after it in upper case. Bytes: ML64.EXE 14.51 and
; ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s '--section=.text$mn' %t64.obj | FileCheck %s --check-prefix=M64
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s '--section=.text$mn' %t32.obj | FileCheck %s --check-prefix=M32

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
 rep MOVSB
 REP stosd
 REPNE SCASB
 repe cmpsb
 lock INC dword ptr [ecx]
 LOCK XADD dword ptr [ecx], eax
 xchg eax, ebx
 lock xchg eax, dword ptr [ecx]
 repne ret
end

; M64:      Contents of section .text$mn:
; M64-NEXT: 0000 f3a4f3ab f2aef3a6 f067ff01 f0670fc1
; M64-NEXT: 0010 0193f067 8701f2c3

; M32:      Contents of section .text$mn:
; M32-NEXT: 0000 f3a4f3ab f2aef3a6 f0ff01f0 0fc10193
; M32-NEXT: 0010 f08701f2 c3
