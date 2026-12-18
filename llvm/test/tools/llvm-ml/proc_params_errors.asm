; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2012:PROC, MACRO, or macro repeat directive must precede LOCAL
 LOCAL a:dword
f PROC p1:dword
 LOCAL x:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : P1
 LOCAL P1:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unrecognized type in LOCAL directive
 LOCAL y:nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a variable cannot have this type
 LOCAL z:near
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: invalid number of elements
 LOCAL n[-1]:byte
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : rcx
 LOCAL rcx:byte
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : x
x:
 nop
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2012:PROC, MACRO, or macro repeat directive must precede LOCAL
 LOCAL late:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: {{.*}}
 lea rax, OFFSET x
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2144:cannot nest procedures
g PROC
 ret
f ENDP

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ebx
h PROC USES ebx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : far
i PROC far
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: USES is not allowed with FRAME
j PROC FRAME USES rbx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2131:VARARG parameter requires C calling convention
k PROC a1:VARARG

END
