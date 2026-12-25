; The value of a RECORD in data: ML.EXE names each field that is wrong, then says
; it of the whole value if the fields together do not fit 1 or 2 bytes. The
; variable is defined all the same. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
R1 record a1:3, b1:5
R2 record c1:7, d1:9
R4 record e1:12, f1:12
S1 struct
 a byte 1
 r R1 <1,2>
 b dword 3
S1 ends
.data
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
x1 R1 <8,0>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : b1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
x2 R1 <0,256>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1{{$}}
x3 R1 <-1,0>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : b1{{$}}
x4 R1 <7,255>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : b1{{$}}
x5 R1 <-1,-300>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
x6 R1 <-5,0>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : c1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
x7 R2 <999,1>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : e1{{$}}
x8 R4 <99999,1>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size : a1{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
x9 S1 <1,<9,1>,3>
.code
 mov al, x1
 mov al, x9.r
 mov eax, x9.b
end
