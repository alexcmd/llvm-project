; Fields of a structure type with a wrong initializer, as ML64.EXE 14.51
; reports them. The errors are of the first pass: in the second one ML64.EXE
; then says of any statement at most its first error.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.data
inner_struct STRUCT
  a BYTE ?
inner_struct ENDS

struct_test STRUCT
; A field of a structure type takes no '?' (A2179), nor one in a DUP (A2179,
; then the missing ')'). A structure left without a field cannot be instanced
; (A2159), whatever its initializer is.
  struct_arr inner_struct 4 DUP (?)
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2065:expected : )

  struct_scalar inner_struct ?
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2179:structure improperly initialized
; CHECK: :[[# @LINE - 2]]:{{[0-9]+}}: error: A2008:syntax error : in structure

struct_test ENDS

t7 struct_test <<<>, <>, <>, <>, <>>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2159:structure cannot be instanced

t8 struct_test <,<<>, <>>>
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2159:structure cannot be instanced

END
