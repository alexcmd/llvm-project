; A macro without ENDM. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
m1 macro
 nop
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A1008:unmatched macro nesting{{$}}
end
