; ML.EXE reports an error in a macro, or in a '%' line, on the line that calls
; it (ML64.EXE 14.51 and ML.EXE 14.51).

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,CHECK64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,CHECK32 --implicit-check-not=error:

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2034:must be in segment block
% db 1
ifndef rax
.686
.model flat, c
endif
m1 macro
 mov eax, rax
endm
mp macro n
n&_f proc uses ebx, a1:dword
 local z:dword
 mov z, eax
n&_f endp
endm
.code
ifndef rax
; CHECK32: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : rax
 m1
; CHECK32: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : rax
 m1
else
; CHECK64: :[[# @LINE + 3]]:{{[0-9]+}}: error: A2008:syntax error : ebx
; CHECK64: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2012:PROC, MACRO, or macro repeat directive must precede LOCAL
; CHECK64: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : ab_f
 mp ab
endif
end
