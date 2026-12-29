; A real number given by its bits can start with one more zero; the sign counts
; for a REAL10 only. Values: ML64.EXE 14.51 and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section=.data %t64.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s --section=.data %t32.obj | FileCheck %s

ifndef rax
.686
.xmm
.model flat, c
endif
.data
a1 real4 0BF800000r
a2 real4 03F800000r
a3 dword 0BF800000r
a4 real8 0BFF0000000000000r
a5 real8 3FF0000000000000r
a6 real10 0BFFF8000000000000000r
a7 real10 -3FFF8000000000000000r
end

; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 000080bf 0000803f 000080bf 00000000
; CHECK-NEXT: 0010 0000f0bf 00000000 0000f03f 00000000
; CHECK-NEXT: 0020 00000080 ffbf0000 00000000 0080ffbf
