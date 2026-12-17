; RUN: not llvm-ml64 /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.code
f PROC
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: undefined symbol 'inner'
inner:
 ret
f ENDP
 jmp inner

END
