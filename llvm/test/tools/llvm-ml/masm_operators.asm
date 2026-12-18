; ML64.EXE 14.51: TYPE TYPE, a type keyword as a value, SIZEOF and LENGTHOF
; with an index (memory at that address), OPATTR and .TYPE, NEAR PTR of data
; (its address), SIZEOF of a constant of EXTERN (its value), THIS (a label of
; its own) and OFFSET in brackets for LEA.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s

; CHECK:      b8 02 00 00 00 mov eax, 0x2
; CHECK-NEXT: b8 04 00 00 00 mov eax, 0x4
; CHECK-NEXT: b8 08 00 00 00 mov eax, 0x8
; CHECK-NEXT: 8b 04 25 11 00 00 00 mov eax, dword ptr [0x11]
; CHECK-NEXT: 8b 04 25 05 00 00 00 mov eax, dword ptr [0x5]
; CHECK-NEXT: b8 2a 00 00 00 mov eax, 0x2a
; CHECK-NEXT: b8 30 00 00 00 mov eax, 0x30
; CHECK-NEXT: b8 24 00 00 00 mov eax, 0x24
; CHECK-NEXT: b8 22 00 00 00 mov eax, 0x22
; CHECK-NEXT: b8 2a 00 00 00 mov eax, 0x2a
; CHECK-NEXT: b8 2a 00 00 00 mov eax, 0x2a
; CHECK-NEXT: b8 00 00 00 00 mov eax, 0x0
; CHECK-NEXT: IMAGE_REL_AMD64_ADDR32 a
; CHECK-NEXT: b8 00 00 00 00 mov eax, 0x0
; CHECK-NEXT: IMAGE_REL_AMD64_ADDR32 f1
; CHECK:      <$$000045>:
; CHECK-NEXT: 8b 05 00 00 00 00 mov eax, dword ptr [rip]
; CHECK-NEXT: IMAGE_REL_AMD64_REL32 $$000045
; CHECK-NEXT: 8d 83 00 00 00 00 lea eax, [rbx]
; CHECK-NEXT: IMAGE_REL_AMD64_ADDR32 a

extern f1:abs
S1 struct
 f dd 5
 g dw 2 dup (3)
S1 ends
.data
pad dq 0
a dd 5
b dw 3 dup (4)
s S1 2 dup (<>)
.code
mov eax, type type b
mov eax, dword
mov eax, qword
mov eax, sizeof s[1]
mov eax, lengthof b[2]
mov eax, opattr a
mov eax, opattr eax
mov eax, opattr 5
mov eax, opattr [rbx]
mov eax, opattr s
mov eax, .type a
mov eax, near ptr a
mov eax, sizeof f1
mov eax, this dword
lea eax, [offset a + rbx]
end
