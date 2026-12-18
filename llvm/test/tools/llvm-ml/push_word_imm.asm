; PUSH of a WORD constant (LOWWORD or HIGHWORD of an operand that HIGH, LOW,
; HIGH32 or LOW32 has typed) pushes a word: 66 68 iw. LOWWORD of a plain number
; has no type. Values: ML64.EXE and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -d --x86-asm-syntax=intel %t.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /DX32 /Fo %t32.obj %s
; RUN: llvm-objdump -d --x86-asm-syntax=intel %t32.obj | FileCheck %s

ifdef X32
.686
.model flat
endif
.code
 push lowword (low 5)
 push lowword high 1234h
 push highword (low32 12345678h)
 push lowword (low32 12345678h)
 push lowword high32 high32 14
 push - lowword (low 5)
 push lowword (low 5) + 1
 push lowword 5
 push 1 + lowword (low 5)
end

; CHECK:      66 68 05 00 push 0x5
; CHECK-NEXT: 66 68 12 00 push 0x12
; CHECK-NEXT: 66 68 34 12 push 0x1234
; CHECK-NEXT: 66 68 78 56 push 0x5678
; CHECK-NEXT: 66 68 00 00 push 0x0
; CHECK-NEXT: 66 68 fb ff push 0xfffb
; CHECK-NEXT: 66 68 06 00 push 0x6
; CHECK-NEXT: 6a 05       push 0x5
; CHECK-NEXT: 6a 06       push 0x6
