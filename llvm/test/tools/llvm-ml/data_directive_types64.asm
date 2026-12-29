; ML64.EXE takes DB, DW, DD, DF and DQ as types of 4, 8, 16, 4 and 8 bytes.
; Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section=.data --section='.text$mn' %t64.obj | FileCheck %s

TB typedef DB
TW typedef DW
TD typedef DD
TF typedef DF
TQ typedef DQ
extern eb:DB, ew:DW, ed:DD, ef:DF, eq1:DQ
S1 struct
 a byte 1
 b TD 2
 c1 TB 3
S1 ends
.data
a1 TB 1, 2
a2 TW 1, -2
a3 TD 1
a4 TF 1
a5 TQ 1
a6 TB 1.0
a7 S1 <>
t1 byte type TB, type TW, type TD, type TF, type TQ
t2 byte type eb, sizeof ew, size ed, type ef, lengthof ed
.code
f proc p1:qword, p2:DD, p3:qword
 local b1:byte, b2:DW
 lea rax, p2
 lea rax, p3
 lea rax, b2
 ret
f endp
 mov eax, eb
 mov rax, ew
 mov eb, 5
 mov ew, 5
 movups xmm0, ed
 movups xmm0, eb
end

; ML64.EXE 14.51 and llvm-ml64 both write .text$mn before .data (measured).
; CHECK:      Contents of section .text$mn:
; CHECK-NEXT: 0000 55488bec 4883c4f0 488d4518 488d4528
; CHECK-NEXT: 0010 488d45f4 c9c38b05 00000000 488b0500
; CHECK-NEXT: 0020 000000c7 05000000 00050000 0048c705
; CHECK-NEXT: 0030 00000000 05000000 0f100500 0000000f
; CHECK-NEXT: 0040 10050000 0000
; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 01000000 02000000 01000000 00000000
; CHECK-NEXT: 0010 feffffff ffffffff 01000000 00000000
; CHECK-NEXT: 0020 00000000 00000000 01000000 01000000
; CHECK-NEXT: 0030 00000000 0000803f 01020000 00000000
; CHECK-NEXT: 0040 00000000 00000000 00030000 00040810
; CHECK-NEXT: 0050 04080408 100401
