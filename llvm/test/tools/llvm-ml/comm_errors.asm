; Errors of COMM, as ML64.EXE 14.51 and ML.EXE 14.51 give them.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,CHECK64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,CHECK32 --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2090:positive value expected
comm f1:abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2090:positive value expected
comm f7:dword:0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in directive
comm f12
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2096:segment, group, or segment register expected
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2090:positive value expected
comm f13:dword:2:3
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2104:invalid type for a data declaration
comm f20:near
ifdef rax
; CHECK64: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : near
comm near f2:dword:4
; CHECK64: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : far
comm far f3:word:3
else
; CHECK32: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2211:FAR not allowed in flat model comm variables
comm far f3:word:3
endif
end
