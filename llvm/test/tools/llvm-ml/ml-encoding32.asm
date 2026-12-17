; /ml64-encoding in 32-bit code. Values: ML.EXE 14.51.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d --x86-asm-syntax=intel %t.obj | FileCheck %s

.686
.model flat
.code
 ret 0
 retf 0
 ret 4
 push ds
 push cs
 push fs
 pop fs
 pop es
 pop ss
END

; CHECK:      0: c3 ret
; CHECK-NEXT: 1: cb retf
; CHECK-NEXT: 2: c2 04 00 ret 0x4
; CHECK-NEXT: 5: 1e push ds
; CHECK-NEXT: 6: 0e push cs
; CHECK-NEXT: 7: 0f a0 push fs
; CHECK-NEXT: 9: 0f a1 pop fs
; CHECK-NEXT: b: 07 pop es
; CHECK-NEXT: c: 17 pop ss
