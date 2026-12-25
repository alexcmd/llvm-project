; ML.EXE stores an integer as such in data of a TYPEDEF of REAL4, REAL8 or
; REAL10. Values: ML64.EXE 14.51 and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section=.data %t64.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s --section=.data %t32.obj | FileCheck %s

ifndef rax
.686
.xmm
.model flat, c
endif
T4 typedef real4
T8 typedef real8
TA typedef real10
TT typedef T4
S1 struct
 a T4 5
 b T8 1.5
 c1 T4 2 dup (1.0)
S1 ends
.data
a1 T4 5
a2 T4 1.5, -1.5
a3 T8 2 dup (1), 3
a4 T8 2.5
a5 TA 5
a6 TA 1.5
a7 TT 6
a8 T4 1+2
a9 S1 <>
b1 S1 <1,2,<3,4>>
b2 S1 <-1.5,-2>
 T4 9
b3 T4 3F800000r
end

; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 05000000 0000c03f 0000c0bf 01000000
; CHECK-NEXT: 0010 00000000 01000000 00000000 03000000
; CHECK-NEXT: 0020 00000000 00000000 00000440 05000000
; CHECK-NEXT: 0030 00000000 00000000 00000000 00c0ff3f
; CHECK-NEXT: 0040 06000000 03000000 05000000 00000000
; CHECK-NEXT: 0050 0000f83f 0000803f 0000803f 01000000
; CHECK-NEXT: 0060 02000000 00000000 03000000 04000000
; CHECK-NEXT: 0070 0000c0bf feffffff ffffffff 0000803f
; CHECK-NEXT: 0080 0000803f 09000000 0000803f
