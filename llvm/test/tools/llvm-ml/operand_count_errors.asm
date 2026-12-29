; Too few and too many operands. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 mov
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 mov eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, ebx, ecx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 add eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 inc
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 inc eax, ebx, ecx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 not
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 mul
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mul eax, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 div eax, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 shl eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 shld eax, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 lea eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 movzx eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 xchg eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 push
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 pop
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : integer{{$}}
 cbw 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : eax{{$}}
 cld eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ebx{{$}}
 cpuid ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : integer{{$}}
 leave 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : st{{$}}
 fchs st(1)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 bswap
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 jmp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 jz
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2152:coprocessor register cannot be first operand{{$}}
 cmpeqps xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2152:coprocessor register cannot be first operand{{$}}
 cmpeqps xmm1, xmm2, xmm3
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 fnstsw
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 enter 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in instruction{{$}}
 lgdt
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, ebx,
 
end
