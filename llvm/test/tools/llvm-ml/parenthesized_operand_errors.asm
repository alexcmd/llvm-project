; Parentheses in operands with an error, as ML64.EXE 14.51 reports them.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression
mov eax, (rbx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression
mov eax, [1(2]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
mov eax, [1(2 3)]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression
mov eax, [1(2))]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2208:missing left parenthesis in expression
mov eax, [1(1)]]]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2207:missing right parenthesis in expression
mov eax, [1(
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
mov eax, [1()
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov rax, (rbx+1)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov rax, (rbx)(2)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov rax, 1 + (rbx)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
lea rax, (rbx)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression
mov rax, [1([2])]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov rax, ((rbx+1))
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov rax, 1+((rbx))
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,
mov eax, [rbx(1,2)]
END
