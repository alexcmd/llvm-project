; Errors of the 32-bit ML.EXE 14.51 for constants of more than 32 bits; DQ,
; EQU, = and PUSH take them.

; RUN: not llvm-ml /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.386
.model flat
.data
dq 1 shl 32
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dd 0ffffffffh + 1
x1 equ 1 shl 32
x2 = (1 shl 32) + 5
; A text macro: the error is at the line that uses it.
zk0 equ 100000000h
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
dd zk0
.code
push x2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size
mov eax, x2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, 0ffffffffh + 1
end
