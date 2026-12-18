; RUN: not llvm-ml -filetype=s %s /Fo - 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: env INCLUDE=%S not llvm-ml -filetype=s %s /X /Fo - 2>&1 | FileCheck %s --implicit-check-not=error:

; ML.EXE stops at this fatal error.
; CHECK: :[[# @LINE + 1]]:9: error: A1000:cannot open file : included.inc
include included.inc

.code

t1:
mov eax, Const

t2:
push_pop ebx

end
