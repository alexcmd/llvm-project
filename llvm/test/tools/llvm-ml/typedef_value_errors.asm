; The values of data of a TYPEDEF. As ML64.EXE 14.51 reports.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

T4 typedef real4
T8 typedef real8
TA typedef real10
TD typedef DD
.data
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2050:real or BCD number not allowed{{$}}
a1 T4 -1.5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2050:real or BCD number not allowed{{$}}
a2 T8 +1.5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected{{$}}
a3 T4 -5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size{{$}}
a4 T4 123456789012
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable{{$}}
a5 T8 3FF0000000000000r
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable{{$}}
a6 TA 3FFF8000000000000000r
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable{{$}}
a7 TD 1.5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2176:floating-point initializer on an integer variable{{$}}
a8 qword 03FF0000000000000r
end
