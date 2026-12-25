; An IF without ENDIF that skips END. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.code
if 0
 nop
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2088:END directive required at end of file{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : if-else{{$}}
end
