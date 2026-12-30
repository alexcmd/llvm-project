; Wrong initializers of structures, as ML64.EXE 14.51 reports them. A type of
; its own per statement: after an error on a type ML64.EXE says less about the
; next one, and so it does of every statement once a line before had an error
; of the first pass (struct_field_errors.asm, struct_directive_errors.test).

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.data
S1 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S1 ENDS

x1 S1 <<1,2,3>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure

S2 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S2 ENDS

; A literal for an array field that is no DUP: A2181, A2138 for the first
; value, and A2036 with more values than the field has.
x2 S2 <4>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2138:invalid data initializer

S3 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S3 ENDS

x3 S3 <,<5,6>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2036:too many initial values for structure

S4 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S4 ENDS

x4 S4 <1,2,3>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2138:invalid data initializer
; CHECK: :[[# @LINE - 3]]:{{[0-9]+}}: error: A2036:too many initial values for structure

S5 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S5 ENDS

x5 S5 <1,2>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2138:invalid data initializer

S6 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S6 ENDS

; What ML64.EXE accepts: one literal for the array field, with a value or
; a literal for the scalar one. Two values in a literal are a literal for the
; array field: A2181, A2138.
x6 S6 <<1,2>,3>
y6 S6 <<1,2>>
z6 S6 <1,2>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2138:invalid data initializer

S7 STRUCT
  arr DWORD ?, ?
  scalar DWORD ?
S7 ENDS

x7 S7 <,<5>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2036:too many initial values for structure

R1 STRUCT
  arr REAL4 ?, ?, ?
  scalar REAL4 ?
R1 ENDS

x8 R1 <<1.0,0.0,-1.0,-2.0>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure

R2 STRUCT
  arr REAL4 ?, ?, ?
  scalar REAL4 ?
R2 ENDS

x9 R2 <2.0>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2138:invalid data initializer

R3 STRUCT
  arr REAL4 ?, ?, ?
  scalar REAL4 ?
R3 ENDS

x10 R3 <,<2.0,-2.0>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2138:invalid data initializer
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2036:too many initial values for structure

R4 STRUCT
  arr REAL4 ?, ?, ?
  scalar REAL4 ?
R4 ENDS

y10 R4 <<1.0,0.0,-1.0>>
END
