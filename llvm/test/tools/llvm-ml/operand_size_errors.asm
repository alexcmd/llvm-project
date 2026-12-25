; Operands of different sizes. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M32 --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 mov al, word ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 mov eax, word ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 mov byte ptr [ebx], eax
 mov ax, bx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 mov ax, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov al, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov eax, bl
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 add eax, qword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 cmp word ptr [ebx], ecx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 cmovz eax, word ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 bt eax, word ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 bt eax, bx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 bt dword ptr [ebx], cx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 cmpxchg eax, bx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 movzx eax, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 xchg eax, bx
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 inc fword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 neg xmmword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 fld byte ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 fild byte ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 setz word ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 ldmxcsr qword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 push byte ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 shl eax, ecx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 shl eax, dword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 shl fword ptr [ebx], cl
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 rol eax, al
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 movbe eax, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 pxor xmm1, dword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 movdqu xmm1, qword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 paddb xmm1, dword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 addps xmm1, qword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov [ebx], dword ptr [ecx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 lgdt dword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size{{$}}
 lgdt [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 lidt tbyte ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 inc qword ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 mul qword ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 add qword ptr [ebx], 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 movzx eax, qword ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 cvtsi2ss xmm1, qword ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 shl qword ptr [ebx], 1
; M64-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 call dword ptr [ebx]
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 call qword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 call byte ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 call xmmword ptr [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 cmpss xmm1, [ebx], 0
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 cmpeqsd xmm1, [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 mov al, 256
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size{{$}}
 add ax, 70000
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 int 256
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 enter 5, 256
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction{{$}}
 enter 70000, 0
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 pshufd xmm1, xmm2, 256
end
