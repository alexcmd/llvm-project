; ML.EXE: LOWWORD of an address is its 16-bit relocation (DIR16), in data and
; in an instruction, as ML.EXE 14.51 writes it.

; RUN: llvm-ml /nologo /c /Fo %t.obj %s
; RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=TEXT
; RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=DATA
; RUN: llvm-readobj --sections --section-data %t.obj | FileCheck %s --check-prefix=BYTES

.686
.model flat, c
.data
v db 5
w dw lowword offset v
.code
mov ax, lowword offset v
mov ax, lowword (offset v + 3)
end

; TEXT: Section ({{[0-9]+}}) .text
; TEXT-NEXT:   0x2 IMAGE_REL_I386_DIR16 v
; TEXT-NEXT:   0x6 IMAGE_REL_I386_DIR16 v
; DATA: Section ({{[0-9]+}}) .data
; DATA-NEXT:   0x1 IMAGE_REL_I386_DIR16 v
; BYTES-DAG: 0000: 66B80000 66B80300
; BYTES-DAG: 0000: 050000
