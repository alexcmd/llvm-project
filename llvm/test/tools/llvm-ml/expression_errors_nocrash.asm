; Errors, not crashes: '.' (before the first segment too), a register in a
; constant expression, a division by zero. ML.EXE gives an error for each.

; RUN: not llvm-ml64 /nologo /c /Fo %t.obj %s 2>&1 | FileCheck %s --implicit-check-not=error:

x1 = .
; CHECK: :[[#@LINE-1]]:6: error: A2081:missing operand after unary operator
x2 = eax
; CHECK: :[[#@LINE-1]]:6: error:
x3 = 1 + ebx * 2
; CHECK: :[[#@LINE-1]]:6: error:
x4 = 5 / 0
; CHECK: :[[#@LINE-1]]:8: error: A2169:divide by zero in expression
if 1 / 0
; CHECK: :[[#@LINE-1]]:6: error: A2169:divide by zero in expression
endif
x5 textequ %(4 mod 0)
; CHECK: :[[#@LINE-1]]:16: error: A2169:divide by zero in expression
.data
dd 5 mod 0
; CHECK: :[[#@LINE-1]]:6: error: A2169:divide by zero in expression
dd .
; CHECK: :[[#@LINE-1]]:4: error: A2081:missing operand after unary operator
dd eax
; CHECK: :[[#@LINE-1]]:4: error: A2032:invalid use of register
dd 1, eax + 1
; CHECK: :[[#@LINE-1]]:7: error: A2032:invalid use of register
.code
mov eax, 5 / (3 - 3)
; CHECK: :[[#@LINE-1]]:12: error: A2169:divide by zero in expression
mov eax, ebx / 2
; CHECK: :[[#@LINE-1]]:14: error:
mov eax, .
; CHECK: :[[#@LINE-1]]:10: error: unknown token in expression
end
