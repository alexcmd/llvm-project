; A STRUCT and the UNION in it without ENDS at END. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
.data
S1 struct
 a dword 1
 union
  b dword ?
; CHECK-DAG: :[[# @LINE + 4]]:{{[0-9]+}}: error: A2037:statement not allowed inside structure definition{{$}}
; CHECK-DAG: :[[# @LINE + 3]]:{{[0-9]+}}: error: A2088:END directive required at end of file{{$}}
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2008:syntax error{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : S1{{$}}
end
