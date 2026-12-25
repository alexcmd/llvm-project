; Instructions that ML64.EXE 14.51 does not know.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

.code
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : aaa{{$}}
 aaa
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : aad{{$}}
 aad
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : aam{{$}}
 aam
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : aam{{$}}
 aam 5
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : aas{{$}}
 aas
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : daa{{$}}
 daa
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : das{{$}}
 das
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : into{{$}}
 into
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pushfd{{$}}
 pushfd
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : popfd{{$}}
 popfd
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : salc{{$}}
 salc
 pushfq
 popfq
end
