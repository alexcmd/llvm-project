; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected section directive
l0 LABEL dword

R1 RECORD hi:3, lo:5
S1 STRUCT
 a dword ?
S1 ENDS
COUNT TYPEDEF dword
CODE TYPEDEF near

.data
x dword 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unrecognized type in LABEL directive
l1 LABEL nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unrecognized type in LABEL directive
l2 LABEL dd
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected newline in LABEL directive
l3 LABEL dword 5
; CHECK: error: symbol 'x' is already defined
x LABEL dword

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: redefinition of type 'COUNT'
COUNT TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'x' is already defined
x TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'S1' is already defined
S1 TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unrecognized type in TYPEDEF directive
T1 TYPEDEF nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: there is no data of type 'CODE'
y CODE 0

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: redefinition of record 'R1'
R1 RECORD hi:3, lo:6
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'lo' is already defined
R2 RECORD lo:5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'a' is already defined in RECORD directive
R3 RECORD a:5, a:6
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a field has at least one bit
R4 RECORD b:0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: a field has at least one bit
R5 RECORD c:60, d:5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'eax' is a register
R6 RECORD eax:3
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'hi' is already defined
hi byte 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'lo' is already defined
lo EQU 1

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: value of 'hi' does not fit in 3 bits
r1a R1 <8>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: value of 'lo' does not fit in 5 bits
r1b R1 <1,-1>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: too many values for record 'R1'
r1c R1 <1,2,3>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected an initializer for record 'R1'
r1d R1 ?
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected an initializer for record 'R1'
r1e R1 2 dup (1)

END
