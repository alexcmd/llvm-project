; A field of an unknown type was assembled as an instruction, and the structure
; without fields failed the assertion "Align can't be 0".

; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml64 /c /Zi /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

S1 STRUCT
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : nothing
 a nothing ?
S1 ENDS

S2 STRUCT 8
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ptr
 a ptr ?
 b dword ?
S2 ENDS

S3 STRUCT
 STRUCT inner
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2037:statement not allowed inside structure definition
  ret
 ENDS
S3 ENDS

S4 STRUCT
S4 ENDS

.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2159:structure cannot be instanced
v S4 <>
; CHECK: error: A2159:structure cannot be instanced
 S4 <>

END
