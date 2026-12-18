; Errors that ML64.EXE 14.51 reports in its second pass, with its numbers and
; texts.

; RUN: not llvm-ml64 /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
xmmword 5
zmmword ?
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2098:invalid operand for OFFSET
dq offset 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2169:divide by zero in expression
dd 1 / 0
v1 dd 0
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2202:illegal use of segment register
mov eax, ds:[rbx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2202:illegal use of segment register
mov eax, es:[rbx]
mov eax, fs:[rbx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2098:invalid operand for OFFSET
mov eax, offset 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2229:cannot use labels and 32-bit addressing in the same expression
mov eax, v1[ebx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size
mov eax, [rcx*2+rbx]
mov eax, [rbx+rcx*2]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression
mov eax, [[rbx]]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2166:structure field expected
mov eax, [rbx].4
h proc frame
push rbx
.pushreg rbx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2220:Missing .ENDPROLOG
h endp
end
