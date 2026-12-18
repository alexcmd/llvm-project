; The 32-bit ML.EXE: PUSH takes a computed constant of more than 32 bits modulo
; 2^32, as an immediate of 32 bits, and so do all operands with NOT. Typed
; values as in ML64.EXE. Values: ML.EXE 14.51.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.686
.model flat
.data
db lowword 0ffffffffh - low (2), (0ffffffffh) shl 33 + (highword 8)
dd low 0 + 10000h

.code
push -1 shr 1
push 1 shl 32
push (1 shl 32) + 5
push 0ffffffffh + 300h
push 7 shl 31
push 100 - 64 shl lowword 32
push (not 0) shr 4
add ebx, (not 0) shr 4
mov eax, (not 0) shr 4
mov bx, (not 0) shr 4
mov eax, high 37 + + 33 * 80000000h
add ebx, (low32 (21) + not 0ffffffffh)
mov bl, high32 80000000h - high 8
mov eax, -0ffffffffh
push lowword (low 5)
end

; CHECK:      00000000 <.text$mn>:
; CHECK-NEXT: 0: 68 ff ff ff ff push 0xffffffff
; CHECK-NEXT: 5: 68 00 00 00 00 push 0x0
; CHECK-NEXT: a: 68 05 00 00 00 push 0x5
; CHECK-NEXT: f: 68 ff 02 00 00 push 0x2ff
; CHECK-NEXT: 14: 68 00 00 00 80 push 0x80000000
; CHECK-NEXT: 19: 68 64 00 00 00 push 0x64
; CHECK-NEXT: 1e: 68 ff ff ff ff push 0xffffffff
; CHECK-NEXT: 23: 81 c3 ff ff ff ff add ebx, 0xffffffff
; CHECK-NEXT: 29: b8 ff ff ff ff mov eax, 0xffffffff
; CHECK-NEXT: 2e: 66 bb ff ff mov bx, 0xffff
; CHECK-NEXT: 32: b8 00 00 00 80 mov eax, 0x80000000
; CHECK-NEXT: 37: 81 c3 15 00 00 00 add ebx, 0x15
; CHECK-NEXT: 3d: b3 00 mov bl, 0x0
; CHECK-NEXT: 3f: b8 01 00 00 00 mov eax, 0x1
; CHECK-NEXT: 44: 66 68 05 00 push 0x5
; CHECK-DATA:      0000 fd000000 0100 ......
