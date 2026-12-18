; Errors in constant expressions, as ML64.EXE 14.51 gives them; '%' alone,
; X EQU 1 / 0 (a text) and MOV BL, LOWWORD 5 are none.

; RUN: not llvm-ml64 /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

; Before the first segment.
%
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
.
x1 equ 1 / 0
before textequ @CurSeg

.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dq 5 / 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dq 5 mod 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dq 5 shl -1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dq 5 +
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
db 256
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dw -65536
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: empty string
db "", 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: position or length is not in the text
t1 substr <abc>, 4
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: position or length is not in the text
t1 textequ @SubStr(<abc>, 2, 3)
a dd 0

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, 5 / 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, [rbx + rcx / 2]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, not rbx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, 5 *
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov eax, a * 2
mov bl, lowword 5
end
