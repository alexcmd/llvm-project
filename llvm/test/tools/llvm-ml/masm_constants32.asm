; The 32-bit ML.EXE takes no number that needs more than 32 bits, except in the
; middle of an expression and as the difference of labels.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.386
.model flat
.data
dd 0ffffffffh, -0ffffffffh, 1 shl 31, (1 shl 32) shr 1
dq 0ffffffffh, -1, high32 (1 shl 33)
x dd 0
y dd 0
dd (x - y) shr 1
dq y - x

.code
mov eax, not 5
mov eax, 0ffffffffh
mov eax, high 1234h
add ebx, y - x
add ebx, 4
add eax, offset y
; No prefix for the segment register that is the default.
mov eax, ds:[ebx]
mov eax, ss:[ebx]
mov eax, ds:[ebp]
mov eax, ss:[ebp]
mov eax, ds:x
ret
end

; CHECK:      00000000 <.text$mn>:
; CHECK-NEXT: 0: b8 fa ff ff ff mov eax, 0xfffffffa
; CHECK-NEXT: 5: b8 ff ff ff ff mov eax, 0xffffffff
; CHECK-NEXT: a: b8 12 00 00 00 mov eax, 0x12
; CHECK-NEXT: f: 81 c3 04 00 00 00 add ebx, 0x4
; CHECK-NEXT: 15: 83 c3 04 add ebx, 0x4
; CHECK-NEXT: 18: 05 00 00 00 00 add eax, 0x0
; CHECK-NEXT: 00000019: IMAGE_REL_I386_DIR32 y
; CHECK-NEXT: 1d: 8b 03 mov eax, dword ptr [ebx]
; CHECK-NEXT: 1f: 36 8b 03 mov eax, dword ptr ss:[ebx]
; CHECK-NEXT: 22: 3e 8b 45 00 mov eax, dword ptr ds:[ebp]
; CHECK-NEXT: 26: 8b 45 00 mov eax, dword ptr [ebp]
; CHECK-NEXT: 29: a1 00 00 00 00 mov eax, dword ptr [0x0]
; CHECK-NEXT: 0000002a: IMAGE_REL_I386_DIR32 x
; CHECK-NEXT: 2e: c3 ret
; CHECK-DATA:      0000 ffffffff 01000000 00000080 00000080 ................
; CHECK-DATA-NEXT: 0010 ffffffff 00000000 ffffffff ffffffff ................
; CHECK-DATA-NEXT: 0020 02000000 00000000 00000000 00000000 ................
; CHECK-DATA-NEXT: 0030 feffffff 04000000 00000000 ............
