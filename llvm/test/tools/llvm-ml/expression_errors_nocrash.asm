; Errors, not crashes: '.' (before the first segment too), a register in a
; constant expression, a division by zero. ML.EXE gives an error for each.

; RUN: not llvm-ml64 /nologo /c /Fo %t.obj %s 2>&1 | FileCheck %s --implicit-check-not=error:

x1 = .
; CHECK: :[[#@LINE-1]]:6: error: missing operand after unary operator '.'
x2 = eax
; CHECK: :[[#@LINE-1]]:6: error:
x3 = 1 + ebx * 2
; CHECK: :[[#@LINE-1]]:6: error:
x4 = 5 / 0
; CHECK: :[[#@LINE-1]]:8: error: division by zero
if 1 / 0
; CHECK: :[[#@LINE-1]]:6: error: division by zero
endif
x5 textequ %(4 mod 0)
; CHECK: :[[#@LINE-1]]:16: error: division by zero
.data
dd 5 mod 0
; CHECK: :[[#@LINE-1]]:6: error: division by zero
dd .
; CHECK: :[[#@LINE-1]]:4: error: missing operand after unary operator '.'
dd eax
; CHECK: :[[#@LINE-1]]:4: error: invalid use of register 'eax' in data
dd 1, eax + 1
; CHECK: :[[#@LINE-1]]:7: error: invalid use of register 'eax' in data
.code
mov eax, 5 / (3 - 3)
; CHECK: :[[#@LINE-1]]:12: error: division by zero
mov eax, ebx / 2
; CHECK: :[[#@LINE-1]]:14: error:
mov eax, .
; CHECK: :[[#@LINE-1]]:10: error: unknown token in expression
end
