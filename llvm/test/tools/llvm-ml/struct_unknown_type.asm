; A field of an unknown type was assembled as an instruction, and the structure
; without fields failed the assertion "Align can't be 0".

; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml64 /c /Zi /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

S1 STRUCT
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unknown type 'nothing' of a field in 'S1'
 a nothing ?
S1 ENDS

S2 STRUCT 8
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: unknown type 'ptr' of a field in 'S2'
 a ptr ?
 b dword ?
S2 ENDS

S3 STRUCT
 STRUCT inner
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: expected a field in 'inner'
  ret
 ENDS
S3 ENDS

S4 STRUCT
S4 ENDS

.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: 'S4' has no fields
v S4 <>
; CHECK: error: 'S4' has no fields
 S4 <>

END
