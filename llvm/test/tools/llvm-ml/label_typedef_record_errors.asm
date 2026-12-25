; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2034:must be in segment block
l0 LABEL dword

R1 RECORD hi:3, lo:5
S1 STRUCT
 a dword ?
S1 ENDS
COUNT TYPEDEF dword
; ML64.EXE: CODE is a reserved word.
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : TYPEDEF
CODE TYPEDEF near

.data
x dword 1
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2175:invalid qualified type
l1 LABEL nothing
; (The name is taken all the same.)
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict : l1
l1 LABEL byte
; ML64.EXE: DD is a type there.
l2 LABEL dd
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : integer
l3 LABEL dword 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : x
x LABEL dword

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict : COUNT
COUNT TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : x
x TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : S1
S1 TYPEDEF word
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nothing
T1 TYPEDEF nothing
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : y
y CODE 0

; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2007:non-benign record redefinition : lo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2007:non-benign record redefinition : R1
R1 RECORD hi:3, lo:6
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : lo
R2 RECORD lo:5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : a
R3 RECORD a:5, a:6
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2172:too few bits in RECORD : b
R4 RECORD b:0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2089:too many bits in RECORD : R5
R5 RECORD c:60, d:5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : eax
R6 RECORD eax:3
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : hi
hi byte 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : lo
lo EQU 1

; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : hi
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
r1a R1 <8>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : lo
r1b R1 <1,-1>
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
r1c R1 <1,2,3>
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in structure
r1d R1 ?
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2065:expected : )
r1e R1 2 dup (1)

END
