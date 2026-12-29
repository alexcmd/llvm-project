; ML.EXE: a variable of a STRUCT with a wrong value has its type all the same.
; As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
S1 struct
 p dword 5
 s byte 7
S1 ends
.data
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2138:invalid data initializer{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure{{$}}
z S1 <<3>>
.code
 mov al, z.s
 mov eax, z.p
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : t{{$}}
 mov al, z.t
end
