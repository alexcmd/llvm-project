; After an error ML.EXE goes on as it does: a wrong RECORD field of a STRUCT
; is not in it (A2179, then a syntax error "in structure"); a scalar field in
; brackets is A2138 and A2036; each wrong bit field of a record has its
; A2071; a wrong data value has one message; an unknown type of a prototype
; parameter is also A2195. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif

R1 record a:4=3, b:4=2
S1 struct
 p dd 5
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in structure
 z R1 7
 e dd 6
S1 ends
S2 struct
 z R1 {1,1}
 z2 R1 {}
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in structure
 z3 R1 ?
S2 ends
R3 record a1:3=9, b1:5=-1
S4 struct
 z R1 <1,1>
S4 ends
S5 struct
 s S4 <>
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in structure
 s1 S4 <<4,4>>
S5 ends
S3 struct
 a dword ?
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ptr
 p1 ptr byte 0
S3 ends
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : qq
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type
T1 typedef proto :qq
extern f1:abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : f1{{$}}
public f1

.data
v S1 <>
v1 S1 <1>
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2138:invalid data initializer
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure
v2 S1 <1,<3>>
w3 S2 {}
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure
w4 S2 {{5,5},{6},{,7}}
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : b1
x R3 <>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2092:count must be positive or zero
 db -2 dup (1)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable
a3 oword 1.5
; (Each line its own message.)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
a5 xmmword 123456789012345678901234567890h
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
a6 xmmword -123456789012345678901234567890h
end
