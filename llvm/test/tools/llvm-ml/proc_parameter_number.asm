; ML.EXE: a number is no type, and the procedure does not open.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : integer{{$}}
f1 proc a1:dword, a2:5
 ret
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : f1{{$}}
f1 endp
end
