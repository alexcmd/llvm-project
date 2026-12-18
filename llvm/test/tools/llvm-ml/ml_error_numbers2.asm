; ML.EXE error numbers and texts, round 6 (B11/F201).
; Each case alone gives in ML.EXE 14.51 the errors checked here.

; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.686
.model flat, c
extern f1:abs
S1 struct
 p dd 5
 g dw ?
S1 ends
.data
v db 5
; LOW of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict
bl1 db low offset v
; HIGHWORD of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
w2 dw highword offset v
; LOW32 of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
mov eax, low32 offset v
; HIGHWORD of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
mov ax, highword offset v
; field with a segment assumed to ERROR
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2108:use of register assumed to ERROR
mov eax, fs:S1.p
; language type as an operand
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : c
mov eax, c
; register in '='
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
x7 = 1 + ebx * 2
; subtracted register
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, 4 - [ebx]
; subtracted register 2
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, dword ptr [ebx - ecx]
; PUBLIC of an ABS extern
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : f1
public f1
; .186
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.186
; .286
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.286
; TYPEDEF without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : typedef
 typedef dword
; language of PUBLIC and PROC
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2192:symbol language attribute conflict
PUBLIC stdcall j2
.code
j2 proc c a1:dword
 ret
j2 endp
; parameter of PROC and PROTO
f9 proto :dword
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2111:conflicting parameter definition : a
f9 proc a:word
 ret
f9 endp
; FAR COMM
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2211:FAR not allowed in flat model comm variables
comm far f3:word:3
; COMM of no size
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2090:positive value expected
comm f4:abs
; COMM count
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2090:positive value expected
comm f5:dword:0
; PROC of a defined name (fatal at ENDP)
.code
g proc
 ret
g endp
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : g
g proc
 ret
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : g
g endp
end
