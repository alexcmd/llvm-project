; Values of the fields of a STRUCT that do not fit them. As ML64.EXE 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686p
.xmm
.model flat, c
endif
S1 struct
 p byte 7
 q byte 3 dup (?)
S1 ends
S2 struct
 a dword 2 dup (?)
S2 ends
S3 struct
 r real4 1.0
 t real4 2 dup (1.0)
S3 ends
.data
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a1 S1 <<5>>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a2 S1 <{5}>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a3 S1 <,5>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a4 S1 <,?>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a5 S1 <,1+2>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
a6 S1 <,nosuch>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2041:string or text literal too long{{$}}
a7 S1 <,'abcd'>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2041:string or text literal too long{{$}}
a8 S1 <,<'ab'>>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2047:empty (null) string{{$}}
a9 S1 <,''>
b1 S1 <,3 dup (5)>
b2 S1 <,(1+2) dup (5)>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
c1 S2 <5>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
c2 S2 <?>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure{{$}}
c3 S2 <<1,2,3>>
c4 S2 <2 dup (5)>
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2138:invalid data initializer{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure{{$}}
d1 S3 <<1.0>>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2181:initializer must be a string or single item{{$}}
d2 S3 <,1.0>
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2036:too many initial values for structure{{$}}
d3 S3 <,<1.0,2.0,3.0>>
end
