; name TYPEDEF type. Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s --check-prefix=DATA
; RUN: llvm-objdump -d -r --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s

S1 STRUCT
 a dword 5
 b byte 6
S1 ENDS

COUNT TYPEDEF dword
count typedef DWORD     ; The same once more.
AGAIN TYPEDEF COUNT
REAL TYPEDEF real8
WIDE TYPEDEF xmmword
S2 TYPEDEF S1
PCOUNT TYPEDEF ptr COUNT
PLATER TYPEDEF ptr LATER
PVOID TYPEDEF ptr
LATER STRUCT
 c COUNT 7
 d PLATER ?
 e S2 <>
LATER ENDS

.data
v1 COUNT 1, 2
v2 AGAIN 3
v3 REAL 1.0
v4 S2 <8>
v5 PCOUNT v1
v6 LATER <>
v7 WIDE 9
 COUNT 10
 S2 2 dup (<>)
v8 byte TYPE COUNT, SIZEOF S2, TYPE PCOUNT, SIZEOF LATER

.code
f PROC
 mov eax, v1
 mov eax, v2[4]
 mov al, v4.b
 mov ecx, v6.e.a
 mov eax, COUNT ptr [rcx]
 inc COUNT ptr [rcx]
 mov eax, [rcx].S2.a
 mov eax, SIZEOF LATER
 mov eax, TYPE PCOUNT
 mov rax, v5
 fld real8 ptr [rcx]
 ret
f ENDP
IFDEF COUNT
 int 3
ENDIF

END

; DATA:      Contents of section .data:
; DATA-NEXT: 0000 01000000 02000000 03000000 00000000
; DATA-NEXT: 0010 0000f03f 08000000 06000000 00000000
; DATA-NEXT: 0020 00070000 00000000 00000000 00050000
; DATA-NEXT: 0030 00060900 00000000 00000000 00000000
; DATA-NEXT: 0040 00000a00 00000500 00000605 00000006
; DATA-NEXT: 0050 04050811

; CHECK:      <f>:
; CHECK-NEXT: 0: mov eax, dword ptr [rip] # 0x6 <f+0x6>
; CHECK-NEXT: 0000000000000002: IMAGE_REL_AMD64_REL32 v1
; CHECK-NEXT: 6: mov eax, dword ptr [rip + 0x4] # 0x10 <f+0x10>
; CHECK-NEXT: 0000000000000008: IMAGE_REL_AMD64_REL32 v2
; CHECK-NEXT: c: mov al, byte ptr [rip + 0x4] # 0x16 <f+0x16>
; CHECK-NEXT: 000000000000000e: IMAGE_REL_AMD64_REL32 v4
; CHECK-NEXT: 12: mov ecx, dword ptr [rip + 0xc] # 0x24 <f+0x24>
; CHECK-NEXT: 0000000000000014: IMAGE_REL_AMD64_REL32 v6
; CHECK-NEXT: 18: mov eax, dword ptr [rcx]
; CHECK-NEXT: 1a: inc dword ptr [rcx]
; CHECK-NEXT: 1c: mov eax, dword ptr [rcx]
; CHECK-NEXT: 1e: mov eax, 0x11
; CHECK-NEXT: 23: mov eax, 0x8
; CHECK-NEXT: 28: mov rax, qword ptr [rip] # 0x2f <f+0x2f>
; CHECK-NEXT: 000000000000002b: IMAGE_REL_AMD64_REL32 v5
; CHECK-NEXT: 2f: fld qword ptr [rcx]
; CHECK-NEXT: 31: ret
; CHECK-NEXT: 32: int3
