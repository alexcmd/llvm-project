; Operands of branches. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
l1:
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2077:instruction does not allow NEAR indirect addressing{{$}}
 jz eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size{{$}}
 jz al
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size{{$}}
 jz xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label{{$}}
 jz 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label{{$}}
 jmp 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label{{$}}
 call 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size{{$}}
 call al
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2023:instruction operand must have size{{$}}
 jmp xmm1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label{{$}}
 loop eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2076:jump destination must specify a label{{$}}
 loop 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2077:instruction does not allow NEAR indirect addressing{{$}}
 jecxz eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 jmp l1, l1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : ,{{$}}
 jz l1, 5
; M64-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2077:instruction does not allow NEAR indirect addressing{{$}}
 jmp eax
; M64-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2077:instruction does not allow NEAR indirect addressing{{$}}
 call ebx
end
