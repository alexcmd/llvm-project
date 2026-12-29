; ML.EXE evaluates the operands of instructions and the values of data in its
; second pass. A fatal error in the first pass prevents that: those errors are
; not reported. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
R1 record a1:3, b1:5
.data
v dword 1
d1 dword nosuch
d3 xmmword 5
x R1 <9,1>
.code
o proc
 mov eax, nosuch
 lea eax, offset nosuch
 mov eax, 1 / 0
 mov eax, [ebx*3]
 mov eax, mask(a1)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : eax{{$}}
 frob eax
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : o1{{$}}
o1 endp
 mov eax, nosuch
end
