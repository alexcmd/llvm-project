; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: LOCAL must follow PROC
 LOCAL a:dword
f PROC p1:dword
 LOCAL x:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'P1' is already defined in LOCAL directive
 LOCAL P1:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unrecognized type in LOCAL directive
 LOCAL y:nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a variable cannot have this type
 LOCAL z:near
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: invalid number of elements
 LOCAL n[-1]:byte
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'rcx' is a register
 LOCAL rcx:byte
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'x' is already defined
x:
 nop
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: LOCAL must follow PROC
 LOCAL late:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: {{.*}}
 lea rax, OFFSET x
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a nested procedure, or one that contains another, cannot have parameters
g PROC
 ret
f ENDP

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: invalid register 'ebx' in USES
h PROC USES ebx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: far procedures exist in 32-bit code only
i PROC far
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: USES is not allowed with FRAME
j PROC FRAME USES rbx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: VARARG needs the language type C
k PROC a1:VARARG

END
