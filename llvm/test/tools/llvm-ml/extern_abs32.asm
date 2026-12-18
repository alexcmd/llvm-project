; EXTERN name:ABS is a constant of 16 or 32 bits that the linker knows.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.386
.model flat
extern count:abs

.data
dw count
dd count
dq count + 1

.code
mov ax, count
mov eax, count
add bx, count
enter count, 0
mov eax, [ebx + count]
end

; CHECK:      00000000 <.text$mn>:
; CHECK-NEXT: 0: 66 b8 00 00 mov ax, 0x0
; CHECK-NEXT: 00000002: IMAGE_REL_I386_DIR16 count
; CHECK-NEXT: 4: b8 00 00 00 00 mov eax, 0x0
; CHECK-NEXT: 00000005: IMAGE_REL_I386_DIR32 count
; CHECK-NEXT: 9: 66 81 c3 00 00 add bx, 0x0
; CHECK-NEXT: 0000000c: IMAGE_REL_I386_DIR16 count
; CHECK-NEXT: e: c8 00 00 00 enter 0x0, 0x0
; CHECK-NEXT: 0000000f: IMAGE_REL_I386_DIR16 count
; CHECK-NEXT: 12: 8b 83 00 00 00 00 mov eax, dword ptr [ebx]
; CHECK-NEXT: 00000014: IMAGE_REL_I386_DIR32 count
; CHECK-DATA:      0000 00000000 00000100 00000000 0000 ..............
