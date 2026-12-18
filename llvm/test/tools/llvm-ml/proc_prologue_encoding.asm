; The prologue of a PROC with a frame: mov ebp, esp (mov rbp, rsp) in the
; reg <- r/m form 8B EC, as ML.EXE 14.51 and ML64.EXE 14.51 encode it, also
; without /ml64-encoding.

; RUN: llvm-ml64 /nologo /c /Fo %t64.obj %s
; RUN: llvm-objdump -d %t64.obj | FileCheck %s --check-prefix=X64
; RUN: llvm-ml /nologo /c /Fo %t32.obj %s
; RUN: llvm-objdump -d %t32.obj | FileCheck %s --check-prefix=X86

ifdef rax
.code
h1 proc a:qword
 local l:qword
 mov rax, l
 ret
h1 endp
else
.686p
.model flat, stdcall
.code
h1 proc a:dword
 local l:dword
 mov eax, a
 ret
h1 endp
endif
end

; X64:      55 pushq %rbp
; X64-NEXT: 48 8b ec movq %rsp, %rbp

; X86:      55 pushl %ebp
; X86-NEXT: 8b ec movl %esp, %ebp
