; EQU of a record field and a number: a number, and the next line stays.
; As ML64.EXE 14.51 writes it.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s

R1 record a1:3,b1:5
a2 equ a1 + 1
a3 equ a1 shl 1
.data
x byte a2, a3, a1 + 2
end

; CHECK: 0000 060a07
