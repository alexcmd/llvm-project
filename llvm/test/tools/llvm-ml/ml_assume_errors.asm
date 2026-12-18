; ML.EXE 14.51: .MODEL FLAT assumes FS and GS to ERROR, ASSUME changes it;
; labels of code in data, the distance of two labels as a count, a factor or
; next to a 32-bit register, and the operand errors of SIZEOF, LENGTHOF, PTR
; and HIGH.

; RUN: not llvm-ml /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.386
.model flat, c
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : public
f3 proto near c public :dword
S1 struct
 f dd 5
S1 ends
.data
a dd 1, 2
b dd 3
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
l1 label near
l2 label byte
T1 typedef word
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
mov eax, fs:[0]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
mov eax, gs:[ebx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
mov eax, fs:[ebx].S1.f
assume fs:nothing
mov eax, fs:[0]
assume gs:error
assume es:error
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
mov eax, es:[ebx]
assume cs:nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
imul eax, ebx, b - a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
shl eax, b - a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2155:cannot use 16-bit register with a 32-bit address
mov ecx, [ebx + b - a]
mov ecx, [ebx + (b - a)*2]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size
enter b4 - a1, 0
a1: nop
b4: nop
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression
mov eax, sizeof (b) + 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator
mov eax, sizeof [b]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2143:expected data label
mov eax, lengthof T1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov [T1 ptr eax], 1
mov eax, [[ebx]]
mov eax, offset a + 4[4]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
mov ax, high a
end
