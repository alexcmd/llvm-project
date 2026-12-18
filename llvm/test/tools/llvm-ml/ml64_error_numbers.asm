; ML64.EXE error numbers and texts for statements that both reject.
; Each statement alone gives in ML64.EXE 14.51 the error checked here.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

extern f1:abs
S1 struct
 p dd ?
 g dw ?
S1 ends
T1 typedef dword
T2 typedef proto
.data
a dd 1, 2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
 db f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ptr
T4 typedef dword ptr
T5 typedef DD
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : R8
R8 record j1:16, j2:17=1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : R8
x4 R8 <>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : y
y CODE 0
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : a1
f proc c a1:dword, a2:vararg
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : a2
f2 proc a1:dword a2:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : rbx
f3 proc frame uses rbx rsi, a1:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type
f4 proc p1:
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type
f5 proc p1:foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : [
f6 proc a1[2]:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : language
option language:stdcall
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : near
f7 proto near c public :dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : f2
extern c f2:abs, f3:abs
f8 proc
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in directive
 local
f8 endp
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
cmp ax, f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
call T2 ptr ebx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, [rsp*1 + rbx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2027:operand must be a memory expression
mov eax, fs:S1.g
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : endp
T1 endp
; (F4 and f5 opened after the wrong type of their parameter.)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : f5
end
