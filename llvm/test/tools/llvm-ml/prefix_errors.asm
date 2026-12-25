; A prefix where there can be none. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --check-prefixes=CHECK,M64 --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.data
v dword ?
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 lock mov v, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2070:invalid instruction operands{{$}}
 lock add eax, v
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2067:LOCK must be followed by a memory operation{{$}}
 lock xchg eax, ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 lock movsb
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 lock jmp eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 rep cmpsb
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 rep add v, eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 repe movsb
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 repe ret
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 repne retf
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed{{$}}
 repne stosb
; M64-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2077:instruction does not allow NEAR indirect addressing{{$}}
 repne call ebx
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : lock{{$}}
 lock
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : rep{{$}}
 rep
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : rep{{$}}
 rep nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : lock{{$}}
 lock 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : eax{{$}}
 rep eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : movsb{{$}}
 rep rep movsb
end
