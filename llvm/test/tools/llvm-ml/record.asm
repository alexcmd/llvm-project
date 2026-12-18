; name RECORD field:width[=default], ...: bit fields, the last one in the lowest
; bits. Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s --check-prefix=DATA
; RUN: llvm-objdump -d -r --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s

R1 RECORD hi:3, lo:5=9
r1 record HI:3, LO:5=9          ; The same once more.
R2 RECORD r2a:1=1, r2b:8,       ; A comma continues the line.
          r2c:3=4
R4 RECORD r4a:8=12h, r4b:4, r4c:12=0ABCh
T1 TYPEDEF R1
S1 STRUCT
 q byte 1
 r R1 <2>
 s R1 <3,4>
S1 ENDS

.data
v1 R1 <>
v2 R1 <1>
v3 R1 <,2>
v4 R1 {7,31}
v5 R2 <0,255,1>
v6 R4 <>
v7 T1 2 dup (<1,1>), <5>
 R1 <4,4>
v8 S1 <>
v9 S1 <8,<5,6>>
v10 byte hi, lo, MASK hi, MASK lo, WIDTH hi, WIDTH lo, MASK R1, WIDTH R1
v11 dword r4a, MASK r4a, MASK r4b, WIDTH R4, TYPE R4, SIZEOF R2, SIZEOF v7
v12 dword R4 <1,2,3>

.code
f PROC
 mov al, v1
 and al, MASK hi
 shr al, hi
 and al, NOT MASK lo
 mov cl, WIDTH hi
 mov eax, R4 <1,2,3>
 mov ax, v5
 mov v2, R1 <2,2>
 mov al, v9.r
 mov edx, MASK r4a OR MASK r4c
 mov R1 ptr [rcx], 1
 ret
f ENDP

END

; DATA:      Contents of section .data:
; DATA-NEXT: 0000 092902ff f907bc0a 12002121 a9840149
; DATA-NEXT: 0010 6408a664 0500e01f 0305ff08 10000000
; DATA-NEXT: 0020 0000ff00 00f00000 18000000 04000000
; DATA-NEXT: 0030 02000000 03000000 03200100

; CHECK:      <f>:
; CHECK-NEXT: 0: mov al, byte ptr [rip] # 0x6 <f+0x6>
; CHECK-NEXT: 0000000000000002: IMAGE_REL_AMD64_REL32 v1
; CHECK-NEXT: 6: and al, -0x20
; CHECK-NEXT: 8: shr al, 0x5
; CHECK-NEXT: b: and al, -0x20
; CHECK-NEXT: d: mov cl, 0x3
; CHECK-NEXT: f: mov eax, 0x12003
; CHECK-NEXT: 14: mov ax, word ptr [rip] # 0x1b <f+0x1b>
; CHECK-NEXT: 0000000000000017: IMAGE_REL_AMD64_REL32 v5
; CHECK-NEXT: 1b: mov byte ptr [rip], 0x42 # 0x22 <f+0x22>
; CHECK-NEXT: 000000000000001d: IMAGE_REL_AMD64_REL32_1 v2
; CHECK-NEXT: 22: mov al, byte ptr [rip + 0x1] # 0x29 <f+0x29>
; CHECK-NEXT: 0000000000000024: IMAGE_REL_AMD64_REL32 v9
; CHECK-NEXT: 28: mov edx, 0xff0fff
; CHECK-NEXT: 2d: mov byte ptr [rcx], 0x1
; CHECK-NEXT: 30: ret
