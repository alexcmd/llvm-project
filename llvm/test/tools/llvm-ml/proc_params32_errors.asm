; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.686
.model flat
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a procedure with parameters needs a language type
f PROC p1:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: VARARG needs the language type C
g PROC stdcall p1:VARARG
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: VARARG must be the last parameter
h PROC C p1:VARARG, p2:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a procedure with parameters needs a language type
i PROC PUBLIC C
PUBLIC stdcall j
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: the language type of 'j' differs from that of PUBLIC
j PROC C
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected a language type after OPTION LANGUAGE
OPTION LANGUAGE:pl1

END
