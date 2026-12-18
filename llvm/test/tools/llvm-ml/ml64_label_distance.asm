; ML64.EXE 14.51: the distance of two labels has the type of a DWORD (not for
; PUSH, a byte or a word, before a 32-bit address); next to a 32-bit register it is a displacement, so is
; a constant of EXTERN; a LOCAL in brackets with an index register.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s
; RUN: not llvm-ml64 /nologo /c /DERRORS /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefix=ERR --implicit-check-not=error:
; RUN: not llvm-ml64 /nologo /c /DSTATE /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefix=STATE --implicit-check-not=error:

; CHECK:      81 c3 08 00 00 00 add ebx, 0x8
; CHECK-NEXT: 67 8b 4b 08 mov ecx, dword ptr [ebx + 0x8]
; CHECK-NEXT: 67 8b 83 00 00 00 00 mov eax, dword ptr [ebx]
; CHECK-NEXT: IMAGE_REL_AMD64_ADDR32 f1
; CHECK:      89 44 8d d8 mov dword ptr [rbp + 4*rcx - 0x28], eax

extern f1:abs
.data
a dd 1, 2
b dd 3
.code
ifdef STATE
; After a 32-bit address it may be a BYTE, up to an instruction with a WORD.
mov ecx, [ebx]
; STATE: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
push b - a
mov al, b - a
mov cl, b - a
; STATE: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov bx, b - a
; STATE: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov al, b - a
mov ecx, [ebx]
mov bx, 5
; STATE: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov al, b - a
mov ecx, [ebx]
mov word ptr [rax], 5
; STATE: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
add dl, b - a
else
ifdef ERRORS
; ERR: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
push b - a
; ERR: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov al, b - a
; ERR: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov bx, b - a
endif
add ebx, b - a
mov ecx, [ebx + b - a]
mov eax, [ebx+f1]
f proc
 local arr[10]:dword
 mov [arr+rcx*4], eax
 ret
f endp
endif
end
