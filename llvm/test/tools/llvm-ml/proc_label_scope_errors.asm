; RUN: not llvm-ml64 /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.code
f PROC
inner:
 ret
f ENDP
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : inner
 jmp inner

END
