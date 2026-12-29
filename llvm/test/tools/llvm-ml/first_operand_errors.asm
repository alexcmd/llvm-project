; What the first operand cannot be. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.data
v dword ?
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2001:immediate operand not allowed{{$}}
 mov 5, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2001:immediate operand not allowed{{$}}
 add 5, 6
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2001:immediate operand not allowed{{$}}
 inc 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2001:immediate operand not allowed{{$}}
 pop 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2001:immediate operand not allowed{{$}}
 xchg 5, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 test 5, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 test 5, 6
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2149:byte register cannot be first operand{{$}}
 bt al, 1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2149:byte register cannot be first operand{{$}}
 lea al, v
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2149:byte register cannot be first operand{{$}}
 movzx al, bl
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2150:word register cannot be first operand{{$}}
 addps eax, xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2149:byte register cannot be first operand{{$}}
 movaps al, xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2150:word register cannot be first operand{{$}}
 fld eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2152:coprocessor register cannot be first operand{{$}}
 inc xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2152:coprocessor register cannot be first operand{{$}}
 mov xmm1, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2150:word register cannot be first operand{{$}}
 cmpeqps eax, xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2040:segment register not allowed in context{{$}}
 add ds, ax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 pop cs
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 bswap ax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2000:memory operand not allowed in context{{$}}
 int v
end
