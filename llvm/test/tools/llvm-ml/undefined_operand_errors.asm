; ML.EXE: of an instruction with an undefined symbol only that is an error, and
; only the first one. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
m1 macro
 mov nosuch1, nosuch2
 mov eax, nosuch2
endm
.data
v oword ?
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 mov nosuch, 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 inc nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 fld nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 int nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 ret nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 lea nosuch, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 movzx eax, nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 mov nosuch, nosuch2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 mov eax, [nosuch + nosuch2]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
 add nosuch, nosuch
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch2{{$}}
 m1
; (A symbol that is defined later.)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov later, 5
 inc later2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov v, 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 push v
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 mov v, eax
.data
later oword ?
later2 dword ?
end
