; A parameter of a code type is an address: 6 bytes for FAR. Values: ML64.EXE
; 14.51 and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section='.text$mn' %t64.obj | FileCheck %s --check-prefix=CHECK64
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s --section='.text$mn' %t32.obj | FileCheck %s --check-prefix=CHECK32

ifndef rax
.686
.xmm
.model flat, c
endif
.code
f proc a1:dword, a2:near, a3:far, a4:proc, a5:dword
 lea eax, a1
 lea eax, a2
 lea eax, a3
 lea eax, a4
 lea eax, a5
 mov eax, sizeof a2
 mov eax, sizeof a3
 ret
f endp
end

; CHECK64:      Contents of section .text$mn:
; CHECK64-NEXT: 0000 55488bec 8d45108d 45188d45 208d4528
; CHECK64-NEXT: 0010 8d4530b8 08000000 b8060000 00c9c3
; CHECK32:      Contents of section .text$mn:
; CHECK32-NEXT: 0000 558bec8d 45088d45 0c8d4510 8d45188d
; CHECK32-NEXT: 0010 451cb804 000000b8 06000000 c9c3
