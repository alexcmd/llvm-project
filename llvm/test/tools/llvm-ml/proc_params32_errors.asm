; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.686
.model flat
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2119:language type must be specified
f PROC p1:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2131:VARARG parameter requires C calling convention
g PROC stdcall p1:VARARG
; ML.EXE opens g all the same.
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2144:cannot nest procedures
h PROC C p1:VARARG, p2:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : C
i PROC PUBLIC C
PUBLIC stdcall j
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2144:cannot nest procedures
j PROC C
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pl1
OPTION LANGUAGE:pl1

; (ML.EXE names j, which it opened despite the error.)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : g
END
