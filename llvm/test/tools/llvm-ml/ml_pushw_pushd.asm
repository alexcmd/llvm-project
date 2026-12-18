; ML.EXE 14.51: PUSHW and PUSHD, and PUSH of a constant of EXTERN (ABS), which
; has 32 bits.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s

.386
.model flat
extern f1:abs
.code
; CHECK: 6a 05 push
pushd 5
; CHECK-NEXT: 66 6a 05 push
pushw 5
; CHECK-NEXT: 66 6a 00 push
pushw 70000h
; CHECK-NEXT: 66 68 34 12 push
pushw 1234h
; CHECK-NEXT: 50 push eax
pushd eax
; CHECK-NEXT: 66 50 push ax
pushw ax
; CHECK-NEXT: 06 push es
pushd es
; CHECK-NEXT: 66 06 push es
pushw es
; CHECK-NEXT: 68 00 00 00 00 push
; CHECK-NEXT: IMAGE_REL_I386_DIR32 f1
push f1
; CHECK-NEXT: 66 6a fe push
pushw -2
end
