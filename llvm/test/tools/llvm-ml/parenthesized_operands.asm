; Parentheses in operands, as ML64.EXE 14.51 takes them.
; Outside brackets a 32- or 64-bit register, or a segment register, in
; parentheses as the whole operand is the register. Inside brackets, and after
; a term outside them, a group in parentheses is added to what precedes it.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CODE

; CODE: push{{[[:space:]]+}}rbx
; CODE-NEXT: push{{[[:space:]]+}}rbx
; CODE-NEXT: mov{{[[:space:]]+}}qword ptr {{\[}}rbx{{\]}}, rcx
; CODE-NEXT: mov{{[[:space:]]+}}qword ptr {{\[}}rbx{{\]}}, rcx
; CODE-NEXT: mov{{[[:space:]]+}}eax, fs
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} 0x2{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} 0x2{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} 2{{\*}}rcx{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} rcx {{\+}} 0x2{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} rcx {{\+}} 0x2{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} 0x1{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}rax, qword ptr {{\[}}rbx {{\+}} 0x3{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}eax, dword ptr {{\[}}0x3{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}eax, dword ptr {{\[}}0x6{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}eax, dword ptr {{\[}}0x3{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}eax, dword ptr {{\[}}0x3{{\]}}
; CODE-NEXT: mov{{[[:space:]]+}}eax, 0x3
; CODE-NEXT: mov{{[[:space:]]+}}eax, 0x3
; CODE-NEXT: mov{{[[:space:]]+}}eax, 0x3
; CODE-NEXT: mov{{[[:space:]]+}}eax, 0x3
; CODE-NEXT: mov{{[[:space:]]+}}eax, 0x3
; CODE-NEXT: nop

.code
push (rbx)
push ((rbx))
mov [rbx], (rcx)
mov [rbx], ((rcx))
mov eax, (fs)
mov rax, [rbx(2)]
mov rax, [2(rbx)]
mov rax, [rbx(rcx*2)]
mov rax, [rbx(rcx)(2)]
mov rax, [(rbx)(rcx)(2)]
mov rax, [1(rbx)]
mov rax, [rbx+1(2)]
mov eax, [1(2)]
mov eax, [1(2)(3)]
mov eax, [(1)(2)]
mov eax, [1(1(1))]
mov eax, 1(2)
mov eax, (1)(2)
mov eax, 1((2))
mov eax, ((1 + 2))
mov eax, 1+(2)
nop
END
