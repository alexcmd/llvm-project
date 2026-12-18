; ML64.EXE defines a name and a field all the same after A2084, takes a
; TYPEDEF of a data directive as a type with its size, and opens a PROC whose
; parameter is wrong. As ML64.EXE 14.51 reports.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
k equ 123456789012345678901234567890h
S1 struct
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
 a oword 123456789012345678901234567890h
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
 b tbyte 12345678901234567890h
S1 ends
T1 typedef DD
extern ex2:T1
.data
ka oword k
x S1 <>
y S1 <112233445566778899aabbccddeeffh, 3>
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2022:instruction operands must be the same size
 mov ax, ex2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type
h proc a1:
 ret
h endp
; CHECK: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2006:undefined symbol : foo
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type
h1 proc a1:foo
 ret
h1 endp
end
