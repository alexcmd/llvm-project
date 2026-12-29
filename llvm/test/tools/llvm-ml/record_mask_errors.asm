; ML.EXE: MASK and WIDTH take a name only, not in parentheses. As ML64.EXE 14.51
; and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
R1 record a1:3, b1:5
.data
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression{{$}}
w1 byte mask(a1), width(a1)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression{{$}}
w2 dword mask 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
w3 dword mask
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
w4 dword mask(nosuch)
w5 byte mask a1, width a1
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression{{$}}
 mov eax, mask(a1)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression{{$}}
 mov eax, 1 + width (a1)
 mov eax, mask a1
end
