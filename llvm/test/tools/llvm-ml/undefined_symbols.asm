; ML.EXE has no implicit external: a name used but never defined (nor EXTERN,
; PROTO or COMM) is an undefined symbol on each line that uses it, a label of
; another procedure included. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
extern f1:abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
k = f1
.code
f proc
lab: ret
f endp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : lab
 jmp lab
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nowhere
 jmp nowhere
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nowhere
 call nowhere
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nothere
 mov eax, nothere
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : k
 mov eax, k
; A variable defined later is known.
 mov eax, vfwd.q
; A STRUCT defined later is not, as a qualifier.
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : S2
 mov eax, vfwd.S2.q
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : S3
 mov eax, vfwd.S3.q
.data
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nada
 dd nada
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nope
public nope
S2 struct
 q dd ?
S2 ends
vfwd S2 <>
end
