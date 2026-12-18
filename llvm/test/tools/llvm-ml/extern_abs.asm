; EXTERN name:ABS is a constant of 32 bits that the linker knows.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

extern count:abs

.data
dd count
dq count + 1

.code
mov eax, count
mov rax, count
mov rax, count + 4
add ebx, count
cmp rcx, count
push count
mov eax, dword ptr [rbx + count]
mov eax, [count]
mov eax, type count
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: b8 00 00 00 00 mov eax, 0x0
; CHECK-NEXT: 0000000000000001: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 5: 48 c7 c0 00 00 00 00 mov rax, 0x0
; CHECK-NEXT: 0000000000000008: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: c: 48 c7 c0 04 00 00 00 mov rax, 0x4
; CHECK-NEXT: 000000000000000f: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 13: 81 c3 00 00 00 00 add ebx, 0x0
; CHECK-NEXT: 0000000000000015: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 19: 48 81 f9 00 00 00 00 cmp rcx, 0x0
; CHECK-NEXT: 000000000000001c: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 20: 68 00 00 00 00 push 0x0
; CHECK-NEXT: 0000000000000021: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 25: 8b 83 00 00 00 00 mov eax, dword ptr [rbx]
; CHECK-NEXT: 0000000000000027: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 2b: 8b 04 25 00 00 00 00 mov eax, dword ptr [0x0]
; CHECK-NEXT: 000000000000002e: IMAGE_REL_AMD64_ADDR32 count
; CHECK-NEXT: 32: b8 00 00 00 00 mov eax, 0x0
; CHECK-DATA:      0000 00000000 01000000 00000000 ............
