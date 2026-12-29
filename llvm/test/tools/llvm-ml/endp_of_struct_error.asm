; ML64.EXE: a structure ends no procedure, a fatal error.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

S2 struct
 q dd ?
S2 ends
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : S2
S2 endp
end
