; Expressions without an operand or a parenthesis. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M32 --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.data
v dword ?
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
a1 dd (5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
a2 dd (5]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
a3 dd [5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected{{$}}
a4 dd [5+1]*2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ){{$}}
a5 dd 5)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ){{$}}
a6 dd (5,6)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2208:missing left parenthesis in expression{{$}}
a7 dd 5, 6]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
a8 dd 5+
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
a9 dd 5+, 6
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
b1 dd (5+)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
b2 dd mod 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dd{{$}}
b3 dd dd
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dd{{$}}
b4 dd sizeof dd
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch3{{$}}
b5 dd nosuch1 + nosuch2, nosuch3
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
b6 dd nosuch1 dup (5)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
b7 = nosuch1 + 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
b8 dd sizeof nosuch1
b9 dd [5]
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov eax, [5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov eax, [ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov eax, [ebx)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov eax, (5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov eax, (ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
 mov eax, []
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
 mov eax, ()
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2208:missing left parenthesis in expression{{$}}
 mov eax, [ebx]]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2208:missing left parenthesis in expression{{$}}
 mov eax, 5]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression{{$}}
 mov eax, [ebx ecx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression{{$}}
 mov eax, [ebx 5]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, [ebx, 5]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, [ebx, 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov [ebx, 5
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 inc [ebx, 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, (5, 6)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression{{$}}
 mov (5, 6
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
 mov eax, 5+
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
 mov eax, 5 mod
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
 mov eax, mod 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 mov eax, 5 +, 6
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
 mov eax, -
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
 mov eax, offset
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
 mov eax, sizeof
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
 mov eax, type
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator{{$}}
 mov eax, sizeof [ebx]
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression{{$}}
 mov eax, sizeof ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2098:invalid operand for OFFSET{{$}}
 mov eax, offset [ebx]
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2229:cannot use labels and 32-bit addressing in the same expression{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2098:invalid operand for OFFSET{{$}}
 mov eax, offset v[ebx]
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2206:missing operator in expression{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2094:operand must be relocatable{{$}}
 mov eax, seg 5
; M64-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2206:missing operator in expression{{$}}
; M32-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2094:operand must be relocatable{{$}}
 mov eax, seg ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dd{{$}}
 mov eax, dd
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
 mov eax, sizeof nosuch1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch1{{$}}
 mov eax, type nosuch1
end
