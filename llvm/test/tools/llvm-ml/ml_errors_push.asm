; ML.EXE 14.51: POPD and POPW do not exist, PUSHD and PUSHW take no memory
; operand, no prefix on NOP, ALIGN not above the segment, and the predefined
; segments keep their alignment.

; RUN: not llvm-ml /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.386
.model flat
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : popd
popd
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : popw
popw
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size
pushd [ebx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size
pushw [ebx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed
rep nop
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2189:invalid combination with segment alignment : 16
align 16
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2015:segment attributes cannot change : Alignment
_TEXT segment para public 'CODE'
_TEXT ends
end
