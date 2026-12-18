; ML.EXE error numbers and texts for statements that both reject.
; Each statement alone gives in ML.EXE 14.51 the error checked here.

; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.386
.model flat, c
extern f1:abs
R1 record a1:3, b1:5
S1 struct
 p dd ?
S1 ends
T1 typedef dword
.data
a dd 1, 2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression
x2 R1 <?,1>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
 db f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
 dt f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
 dd eax
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : foo
y1 dword mask foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
T1 dword 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : S1
S1 dword 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2175:invalid qualified type
l1 label
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2175:invalid qualified type
l2 label foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : DD
T3 typedef DD
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in directive
R2 record
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ptr
x ptr byte 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
z1 = .
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2045:missing angle bracket or brace in literal
y2 R1 <1,
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : integer
 2,
 3>
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pushreg
 .pushreg ebp
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : :
f proc c:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : c
h7 proc public c
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in directive
i8 proc uses
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in directive
public c
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : :
extern c:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : a1
h9 proc frame a1:dword
h10 proc frame
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
 .endprolog
 ret
h10 endp
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pl1
OPTION LANGUAGE:pl1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2081:missing operand after unary operator
mov eax, .
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2208:missing left parenthesis in expression
mov eax, 5)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, ebx + 4
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
mov eax, ebx / 2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
mov al, low offset a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2018:invalid use of external symbol : f1
mov eax, f1 eq 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
lea eax, f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
jmp f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
mov al, f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
shl eax, f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2029:multiple base registers not allowed
mov eax, [ebx + ecx + edx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2027:operand must be a memory expression
mov eax, fs:[0].S1.p
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2009:syntax error in expression
mov eax, sizeof 'a'
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
mov eax, seg a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2028:expression must be a code address
mov eax, short a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
mov eax, ptr a
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2166:structure field expected
mov eax, a.4
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : zz
mov eax, [ebx].S1.zz
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : c
mov eax, length c
k equ 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label
jmp k
lab: ret
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : lab
lab: ret
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : y3
y3 S2 <>
S2 struct
 q dd ?
S2 ends
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.8086
end
