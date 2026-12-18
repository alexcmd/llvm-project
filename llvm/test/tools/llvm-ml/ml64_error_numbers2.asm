; ML64.EXE error numbers and texts, round 6 (B11/F201).
; Each case alone gives in ML64.EXE 14.51 the errors checked here.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

extern f1:abs
extern ex2:DD
R1 record a1:3, b1:5
R3 record e1:1
S1 struct
 p dd 5
 z R1 <>
 e dd 6
S1 ends
S2 struct
 q dd ?
 g dw ?
S2 ends
.data
v db 5
; record field then number
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
x0 dword a1 5
; record then number
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
r3 R3 2 dup (<1>)
; negative count of structures
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
zv S2 -1 dup (<>)
; number too large for YMMWORD
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size
y1 ymmword 1234567890123456789012345678901234567890h
; word of an ABS extern
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
 dw f1
; LOWWORD of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
w1 dw lowword offset v
; HIGHWORD of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
w2 dw highword offset v
; LOW of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
bl1 db low offset v
; LOW32 of an address in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
d1 dd low32 offset v
; SEG in data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
 dd seg v
; field of an unknown type
S3 struct
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : p1
 p1 PF 0
S3 ends
; TYPEDEF without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : typedef
 typedef dword
; LABEL without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : label
 label dword
; RECORD without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : record
 record a:1
; PROTO without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : proto
 proto :dword
; STRUCT without a name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : struct
 struct
; CODE is reserved
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dd
CODE dd 1
; CODE is reserved, '='
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error
CODE = 5
; prototype parameter without ':'
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : dword
T9 typedef proto dword
; .186
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.186
; .286p
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.286p
; .8087
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : .
.8087
; register in '=' 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
x5 = 1 + ebx * 2
; register in '=' 2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
x6 = ebx * 2
; register in '=' 3
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
x7 = ebx / 2
; LABEL of no type takes the name
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2175:invalid qualified type
l1 label
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict : l1
l1 label byte
; LABEL of an unknown type
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2175:invalid qualified type
l2 label foo
; PUBLIC of an ABS extern
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : f1
public f1
; LOW of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
mov al, low offset v
; HIGHWORD of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
mov ax, highword offset v
; LOWWORD of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
mov ax, lowword offset v
; LOW32 of an address
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2105:HIGH and LOW require immediate operands
mov eax, low32 offset v
; SEG
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2206:missing operator in expression
mov eax, seg v
; subtracted register 1
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, 4 - [rbx]
; subtracted register 2
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, [4 - rcx]
; subtracted register 3
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2032:invalid use of register
mov eax, dword ptr [rbx - rcx]
; field after brackets with a segment
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size
mov eax, fs:[0].S2.g
; memory of no size, immediate
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
mov [rbx], 5
; memory of no size
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size
inc [rbx]
; variable of the type DD
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands
mov ex2, 5
; ENDP of a structure (fatal)
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : S2
S2 endp
end
