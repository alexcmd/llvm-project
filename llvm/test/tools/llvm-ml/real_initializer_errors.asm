; REAL4, REAL8 and REAL10 take real numbers only; a wrong default of a STRUCT is
; an error where a variable takes it. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
S1 struct
 a real4 1
 b real4 2.0
S1 ends
S2 struct
 c1 real8 5 dup (1)
 d1 dword 5
S2 ends
S3 struct
 e1 S1 <>
S3 ends
.data
v real4 1.0, -2.0, ?, 3F800000r, 2 dup (1.0)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a1 real4 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a2 real8 -5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a3 real10 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a4 real4 1+2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a5 real8 v
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a6 real4 'abcd'
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a7 real4 (1.0)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a8 real4 5 dup (0)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
a9 real4 1.0, 5, 2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
b1 real4 1.0*2
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
b2 real4 nosuch
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : in expression{{$}}
b3 real4
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer{{$}}
b4 real4 3F80r
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2138:invalid data initializer{{$}}
b5 dd 3F80r
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x1 S1 <>
x2 S1 <1.0>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x3 S1 <,3.0>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable{{$}}
x4 S1 <1>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x5 S1 2 dup (<>)
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x6 S2 <>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x7 S2 <,6>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2187:must use floating-point initializer{{$}}
x8 S3 <>
end
