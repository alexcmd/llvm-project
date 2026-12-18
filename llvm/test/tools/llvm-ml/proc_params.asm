; PROC with parameters and USES, LOCAL: prologue, epilogue and the operands.
; Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s

S1 STRUCT
 a dword ?
 b byte 5 dup (?)
S1 ENDS

.code
params PROC p1:qword, p2:ptr S1, p3:word, p4
 mov rax, p1
 mov rcx, p2
 mov ax, P3
 mov eax, p4
 mov eax, [rcx].S1.a
 ret
params ENDP

saved PROC USES rbx rsi
 nop
 ret
saved ENDP

; The stack is 8-byte aligned; a variable by 1, 2 or 4 bytes.
locals PROC
 LOCAL x:dword, y:byte, z:word
 local s:S1, arr[3]:qword,
       c
 mov x, 1
 mov y, 2
 mov z, 3
 mov s.a, 4
 mov s.b[2], 5
 mov arr[8], rax
 mov al, byte ptr arr
 lea rax, arr[rcx*8]
 lea rdx, s[rcx].b
 mov c, SIZEOF arr
 mov c, LENGTHOF arr
 mov c, TYPE arr
 ret
locals ENDP

all PROC USES rbx rdi, p1:dword, p2:dword
 LOCAL x:qword
 test ecx, ecx
 jz skip
 mov eax, p2
 ret
skip:
 mov x, rax
 ret 8
all ENDP

; RET has its own meaning only here.
plain PROC
 ret
plain ENDP

; Nothing but a 'name:' label or an instruction ends the prologue.
late PROC p1:dword
 LOCAL x:dword
early LABEL near
 db 90h
 LOCAL y:dword
start:
 ret
late ENDP

OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
bare PROC p1:dword
 mov eax, p1
 ret
bare ENDP
OPTION PROLOGUE:PROLOGUEDEF
OPTION EPILOGUE:EPILOGUEDEF
again PROC p1:dword
 rep ret
again ENDP

END

; CHECK:      <params>:
; CHECK-NEXT: 0: 55 push rbp
; CHECK-NEXT: 1: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 4: 48 8b 45 10 mov rax, qword ptr [rbp + 0x10]
; CHECK-NEXT: 8: 48 8b 4d 18 mov rcx, qword ptr [rbp + 0x18]
; CHECK-NEXT: c: 66 8b 45 20 mov ax, word ptr [rbp + 0x20]
; CHECK-NEXT: 10: 8b 45 28 mov eax, dword ptr [rbp + 0x28]
; CHECK-NEXT: 13: 8b 01 mov eax, dword ptr [rcx]
; CHECK-NEXT: 15: c9 leave
; CHECK-NEXT: 16: c3 ret
; CHECK:      <saved>:
; CHECK-NEXT: 17: 53 push rbx
; CHECK-NEXT: 18: 56 push rsi
; CHECK-NEXT: 19: 90 nop
; CHECK-NEXT: 1a: 5e pop rsi
; CHECK-NEXT: 1b: 5b pop rbx
; CHECK-NEXT: 1c: c3 ret
; CHECK:      <locals>:
; CHECK-NEXT: 1d: 55 push rbp
; CHECK-NEXT: 1e: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 21: 48 83 c4 d0 add rsp, -0x30
; CHECK-NEXT: 25: c7 45 fc 01 00 00 00 mov dword ptr [rbp - 0x4], 0x1
; CHECK-NEXT: 2c: c6 45 fb 02 mov byte ptr [rbp - 0x5], 0x2
; CHECK-NEXT: 30: 66 c7 45 f8 03 00 mov word ptr [rbp - 0x8], 0x3
; CHECK-NEXT: 36: c7 45 ef 04 00 00 00 mov dword ptr [rbp - 0x11], 0x4
; CHECK-NEXT: 3d: c6 45 f5 05 mov byte ptr [rbp - 0xb], 0x5
; CHECK-NEXT: 41: 48 89 45 dc mov qword ptr [rbp - 0x24], rax
; CHECK-NEXT: 45: 8a 45 d4 mov al, byte ptr [rbp - 0x2c]
; CHECK-NEXT: 48: 48 8d 44 cd d4 lea rax, [rbp + 8*rcx - 0x2c]
; CHECK-NEXT: 4d: 48 8d 54 0d f3 lea rdx, [rbp + rcx - 0xd]
; CHECK-NEXT: 52: c7 45 d0 18 00 00 00 mov dword ptr [rbp - 0x30], 0x18
; CHECK-NEXT: 59: c7 45 d0 03 00 00 00 mov dword ptr [rbp - 0x30], 0x3
; CHECK-NEXT: 60: c7 45 d0 08 00 00 00 mov dword ptr [rbp - 0x30], 0x8
; CHECK-NEXT: 67: c9 leave
; CHECK-NEXT: 68: c3 ret
; CHECK:      <all>:
; CHECK-NEXT: 69: 55 push rbp
; CHECK-NEXT: 6a: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 6d: 48 83 c4 f8 add rsp, -0x8
; CHECK-NEXT: 71: 53 push rbx
; CHECK-NEXT: 72: 57 push rdi
; CHECK-NEXT: 73: 85 c9 test ecx, ecx
; CHECK-NEXT: 75: 74 07 je 0x7e <all+0x15>
; CHECK-NEXT: 77: 8b 45 18 mov eax, dword ptr [rbp + 0x18]
; CHECK-NEXT: 7a: 5f pop rdi
; CHECK-NEXT: 7b: 5b pop rbx
; CHECK-NEXT: 7c: c9 leave
; CHECK-NEXT: 7d: c3 ret
; CHECK-NEXT: 7e: 48 89 45 f8 mov qword ptr [rbp - 0x8], rax
; CHECK-NEXT: 82: 5f pop rdi
; CHECK-NEXT: 83: 5b pop rbx
; CHECK-NEXT: 84: c9 leave
; CHECK-NEXT: 85: c2 08 00 ret 0x8
; CHECK:      <plain>:
; CHECK-NEXT: 88: c3 ret
; CHECK:      <late>:
; CHECK-NEXT: 89: 90 nop
; CHECK-NEXT: 8a: 55 push rbp
; CHECK-NEXT: 8b: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 8e: 48 83 c4 f8 add rsp, -0x8
; CHECK-NEXT: 92: c9 leave
; CHECK-NEXT: 93: c3 ret
; CHECK:      <bare>:
; CHECK-NEXT: 94: 8b 45 10 mov eax, dword ptr [rbp + 0x10]
; CHECK-NEXT: 97: c3 ret
; CHECK:      <again>:
; CHECK-NEXT: 98: 55 push rbp
; CHECK-NEXT: 99: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 9c: c9 leave
; CHECK-NEXT: 9d: c3 ret
