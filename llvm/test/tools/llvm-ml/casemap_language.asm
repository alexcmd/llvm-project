; OPTION CASEMAP:NOTPUBLIC keeps the spelling of a definition, but not over
; the upper case of PASCAL, FORTRAN and BASIC names. As ML.EXE 14.51 writes
; them.

; RUN: llvm-ml /nologo /c /Fo %t.obj %s
; RUN: llvm-readobj --symbols %t.obj | FileCheck %s

.686
.model flat, pascal
.data
public v1
v1 dword 5
.code
public lb
lb:
 ret
end

; CHECK-DAG: Name: V1{{$}}
; CHECK-DAG: Name: LB{{$}}
