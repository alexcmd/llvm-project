; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.686
.model flat
.code
; ML.EXE opens a procedure despite most errors in its header; a nested one at
; its first parameter: the nesting, then the name of that parameter.
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2119:language type must be specified
f PROC p1:dword
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2131:VARARG parameter requires C calling convention
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2144:cannot nest procedures
g PROC stdcall p1:VARARG
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2144:cannot nest procedures
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : p1
h PROC C p1:VARARG, p2:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : C
i PROC PUBLIC C
PUBLIC stdcall j
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2144:cannot nest procedures
j PROC C
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pl1
OPTION LANGUAGE:pl1

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : j
END
