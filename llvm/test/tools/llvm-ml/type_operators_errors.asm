; ML.EXE and ML64.EXE: a data directive is not a type inside the parentheses of SIZEOF and TYPE (A2008).
; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.code
mov eax, sizeof(Db)
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2008:syntax error : Db{{$}}
mov eax, type(Db)
; CHECK: :[[# @LINE - 1]]:{{[0-9]+}}: error: A2008:syntax error : Db{{$}}
