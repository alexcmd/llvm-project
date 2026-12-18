; LOCAL of a code type holds an address (NEAR 8 bytes in 64-bit, 4 in 32-bit,
; FAR 6, NEAR16 2, FAR16 4); a negative count lays the variable out
; backwards, and the frame can become an ADD. Bytes of ML64.EXE 14.51 and
; ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -d %t.obj | FileCheck %s --check-prefix=X64
; RUN: llvm-ml /nologo /c /Fo %t32.obj %s
; RUN: llvm-objdump -d %t32.obj | FileCheck %s --check-prefix=X86

ifdef rax
.code
; X64-LABEL: <l1>:
; X64-NEXT: 55
; X64-NEXT: 48 8b ec
; X64-NEXT: 48 83 c4 f0
; X64-NEXT: 48 8d 45 f8
; X64-NEXT: 48 8d 45 f7
l1 proc
 local a:byte
 local z:far
 local b:byte
 lea rax, z
 lea rax, b
 ret
l1 endp
; X64-LABEL: <l2>:
; X64-NEXT: 55
; X64-NEXT: 48 8b ec
; X64-NEXT: 48 8d 45 04
; X64-NEXT: 48 8d 45 03
l2 proc
 local a:byte
 local n[-2]:dword
 local b:byte
 lea rax, n
 lea rax, b
 ret
l2 endp
; X64-LABEL: <l4>:
; X64-NEXT: 55
; X64-NEXT: 48 8b ec
; X64-NEXT: 48 83 c4 08
; X64-NEXT: 48 8d 45 08
l4 proc
 local n[-1]:qword
 lea rax, n
 ret
l4 endp
; X64-LABEL: <l5>:
; X64-NEXT: 55
; X64-NEXT: 48 8b ec
; X64-NEXT: 48 83 c4 f0
; X64-NEXT: 48 8d 45 f4
; X64-NEXT: 48 c7 45 f4 05 00 00 00
; X64-NEXT: 48 8d 45 f2
l5 proc
 local a:byte
 local z:near
 local w:word
 lea rax, z
 mov z, 5
 lea rax, w
 ret
l5 endp
else
.686
.model flat, c
.code
; X86-LABEL: <_f>:
; X86-NEXT: 55
; X86-NEXT: 8b ec
; X86-NEXT: 83 c4 e8
; X86-NEXT: 8d 45 fa
; X86-NEXT: 8d 45 f4
; X86-NEXT: 8d 45 f0
; X86-NEXT: 8d 45 ec
; X86-NEXT: 8d 45 ea
; X86-NEXT: 8d 45 e9
f proc
 local z:far
 local z2:proc
 local z3:near32
 local z4:far16
 local z5:near16
 local b:byte
 lea eax, z
 lea eax, z2
 lea eax, z3
 lea eax, z4
 lea eax, z5
 lea eax, b
 ret
f endp
endif
end
