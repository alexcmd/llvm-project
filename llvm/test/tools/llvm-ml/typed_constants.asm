; HIGH, LOW, HIGHWORD, LOWWORD, HIGH32 and LOW32 give a value a type: an operand
; or data at least that large takes its low bits, with no check of the range.
; In A + B the type of B wins; it is weak if A has none (100h + LOW 0), and a
; weak type is gone when the low 32 bits fit in a signed byte. A negative number
; of up to 32 bits is taken modulo 2^32 by an operand of 32 bits or less.
; Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.data
db 100h + low 0, 10000h + low 0, lowword 0ffffffffh - low (7fffffffffffffffh)
db lowword 63 + 8 + high32 0ffffffffffffffffh, (0ffffffffh) shl 33 + (highword 8)
dw 10000h + lowword (low 0), low 0 + 10000h, 0ffffh + low 0
dd low 0 + 100000005h, low32 0 + 100000005h

.code
add ebx, (18) - (100000000h)
add ebx, - 31 - high32 0ffffffffffffffffh
add ebx, (0ffffffffh) shl 33 + (highword 8)
add ebx, ((8000000000000000h) + 0) + high32 (65)
add ebx, low32 7fffffffffffffffh + (9 or 24) mod 17
add ebx, -0ffffffffh
add ebx, 100h - low 0ffh
add ebx, 5 + low 0ffh
mov eax, (123456789abh) - lowword (1)
mov eax, low32 0 + 100000005h
mov bl, 33 - 0ffffffffh
mov bl, (highword 63 - 7fffffffffffffffh)
mov bl, high32 80000000h - high 8
mov bl, 100h + low 0
mov bl, -100000005h + low 0
mov bx, 0 - 0ffffffffh
mov bx, 10000h + lowword (low 0)
mov bx, low32 5 + lowword (low 5)
mov rax, - (high 3)
mov rax, -(lowword 0)
mov rax, low32 -1
mov rax, low32 0 + 100000005h
mov rax, 100000005h + low 0
mov rax, -low 5
imul eax, ebx, -0ffffffffh
cmp ax, -0ffffffffh
mov byte ptr [rbx], 33 - 0ffffffffh
mov dword ptr [rbx], -0ffffffffh
push lowword 0 + 100000005h
push (lowword (14) - (100000000h))
push low 0 + lowword 0
push 100h + lowword (low 0)
push low32 0 + 100000005h
push -1 + low32 0
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: 83 c3 12 add ebx, 0x12
; CHECK-NEXT: 3: 83 c3 e2 add ebx, -0x1e
; CHECK-NEXT: 6: 83 c3 00 add ebx, 0x0
; CHECK-NEXT: 9: 83 c3 00 add ebx, 0x0
; CHECK-NEXT: c: 81 c3 07 00 00 00 add ebx, 0x7
; CHECK-NEXT: 12: 83 c3 01 add ebx, 0x1
; CHECK-NEXT: 15: 83 c3 01 add ebx, 0x1
; CHECK-NEXT: 18: 81 c3 04 01 00 00 add ebx, 0x104
; CHECK-NEXT: 1e: b8 aa 89 67 45 mov eax, 0x456789aa
; CHECK-NEXT: 23: b8 05 00 00 00 mov eax, 0x5
; CHECK-NEXT: 28: b3 22 mov bl, 0x22
; CHECK-NEXT: 2a: b3 01 mov bl, 0x1
; CHECK-NEXT: 2c: b3 00 mov bl, 0x0
; CHECK-NEXT: 2e: b3 00 mov bl, 0x0
; CHECK-NEXT: 30: b3 fb mov bl, -0x5
; CHECK-NEXT: 32: 66 bb 01 00 mov bx, 0x1
; CHECK-NEXT: 36: 66 bb 00 00 mov bx, 0x0
; CHECK-NEXT: 3a: 66 bb 0a 00 mov bx, 0xa
; CHECK-NEXT: 3e: 48 b8 00 00 00 00 00 00 00 00 movabs rax, 0x0
; CHECK-NEXT: 48: 48 b8 00 00 00 00 00 00 00 00 movabs rax, 0x0
; CHECK-NEXT: 52: 48 b8 ff ff ff ff 00 00 00 00 movabs rax, 0xffffffff
; CHECK-NEXT: 5c: 48 b8 05 00 00 00 01 00 00 00 movabs rax, 0x100000005
; CHECK-NEXT: 66: 48 b8 05 00 00 00 01 00 00 00 movabs rax, 0x100000005
; CHECK-NEXT: 70: 48 c7 c0 fb ff ff ff mov rax, -0x5
; CHECK-NEXT: 77: 6b c3 01 imul eax, ebx, 0x1
; CHECK-NEXT: 7a: 66 83 f8 01 cmp ax, 0x1
; CHECK-NEXT: 7e: c6 03 22 mov byte ptr [rbx], 0x22
; CHECK-NEXT: 81: c7 03 01 00 00 00 mov dword ptr [rbx], 0x1
; CHECK-NEXT: 87: 6a 05 push 0x5
; CHECK-NEXT: 89: 6a 0e push 0xe
; CHECK-NEXT: 8b: 66 68 00 00 push 0x0
; CHECK-NEXT: 8f: 68 00 01 00 00 push 0x100
; CHECK-NEXT: 94: 68 05 00 00 00 push 0x5
; CHECK-NEXT: 99: 6a ff push -0x1
; CHECK-DATA:      0000 00000046 00000000 00ffff05 00000005 ...F............
; CHECK-DATA-NEXT: 0010 000000 ...
