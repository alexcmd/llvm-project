; ML.EXE 14.51: INVOKE pushes the arguments from the last one (a WORD from a
; register or memory after SUB ESP, 2; a BYTE through AL), calls, and for the
; C language takes them off again.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s

; CHECK:      6a 06 push 0x6
; CHECK-NEXT: 6a 05 push 0x5
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f1@8
; CHECK-NEXT: 83 ec 02 sub esp, 0x2
; CHECK-NEXT: 66 53 push bx
; CHECK-NEXT: 50 push eax
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f1@8
; CHECK-NEXT: 83 ec 02 sub esp, 0x2
; CHECK-NEXT: 66 ff 35 00 00 00 00 push word ptr [0x0]
; CHECK-NEXT: IMAGE_REL_I386_DIR32 w1
; CHECK-NEXT: ff 35 00 00 00 00 push dword ptr [0x0]
; CHECK-NEXT: IMAGE_REL_I386_DIR32 d1
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f1@8
; CHECK-NEXT: a0 00 00 00 00 mov al, byte ptr [0x0]
; CHECK-NEXT: IMAGE_REL_I386_DIR32 b1
; CHECK-NEXT: 50 push eax
; CHECK-NEXT: 68 00 00 00 00 push 0x0
; CHECK-NEXT: IMAGE_REL_I386_DIR32 d1
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f2
; CHECK-NEXT: 83 c4 08 add esp, 0x8
; CHECK-NEXT: 50 push eax
; CHECK-NEXT: 68 00 00 00 00 push 0x0
; CHECK-NEXT: IMAGE_REL_I386_DIR32 d1
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f2
; CHECK-NEXT: 83 c4 08 add esp, 0x8
; CHECK-NEXT: 8a c3 mov al, bl
; CHECK-NEXT: 50 push eax
; CHECK-NEXT: 53 push ebx
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f2
; CHECK-NEXT: 83 c4 08 add esp, 0x8
; CHECK-NEXT: e8 00 00 00 00 call
; CHECK-NEXT: IMAGE_REL_I386_REL32 _f3@0

.model flat, stdcall
f1 proto :dword, :word
f2 proto c :dword, :byte
f3 proto
.data
b1 db 1
w1 dw 2
d1 dd 3
.code
invoke f1, 5, 6
invoke f1, eax, bx
invoke f1, d1, w1
invoke f2, addr d1, b1
invoke f2, offset d1, al
invoke f2, ebx, bl
invoke f3
end
