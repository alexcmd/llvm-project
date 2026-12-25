; A constant of EXTERN where its size does not fit. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M32 --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
extern f1:abs
.data
v dword ?
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 ret f1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 retf f1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 ret f1+1
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict{{$}}
 int f1
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict{{$}}
 enter 5, f1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 imul ax, bx, f1
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict{{$}}
 mov al, f1
 mov eax, f1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dd{{$}}
 mov eax, dd ptr v
end
