; A type larger than the operand or the data is an error, as in ML64.EXE 14.51
; and ML.EXE 14.51.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /DX32 /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifdef X32
.686
.model flat
endif
.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
db 100h + lowword (low 0)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
dw 100h + low32 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
db high 31 - high32 (100)
db 100h + low 0
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov bl, low 5 + high32 0ffh
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov bl, lowword (low 5) + 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov bx, low 0 + low32 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov bl, 100h + lowword (low 0)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error:
mov bl, (not 0) shr 4
mov bl, 5 + lowword (low 5)
mov bl, lowword 5
mov bx, 5 + low32 5
end
