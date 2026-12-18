; ML64.EXE's errors in the header of a procedure.
; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ebx
h PROC USES ebx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : far
i PROC far
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : rbx
j PROC FRAME USES rbx
; ML64.EXE has no language type: VARARG needs none.
k PROC a1:VARARG

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : k
END
