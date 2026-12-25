; ML.EXE does not check the fields of a RECORD literal in an expression. Values:
; ML64.EXE 14.51 and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section=.data %t64.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s --section=.data %t32.obj | FileCheck %s

ifndef rax
.686
.xmm
.model flat, c
endif
R1 record a1:3, b1:5
S1 struct
 a byte 1
 r R1 <1,2>
S1 ends
.data
x1 byte R1 <9,1>
x2 dword R1 <9,1>
x3 dword R1 <1,99>, R1 <-1,0>, R1 <0,256>
x4 dword 5 + R1 <9,1>
k = R1 <9,1>
x5 dword k
x6 S1 <5, R1 <9,1>>
end

; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 21210100 00630000 00e0ffff ff000100
; CHECK-NEXT: 0010 00260100 00210100 000522
