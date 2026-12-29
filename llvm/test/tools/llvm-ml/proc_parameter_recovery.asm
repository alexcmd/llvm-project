; After a wrong type of a parameter ML.EXE goes on with the next one, after a
; wrong name without the rest; the procedure opens in both cases. As ML64.EXE
; 14.51 and ML.EXE 14.51 report.

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error:

ifndef rax
.686
.model flat, c
endif
.data
v dword 1
.code
; CHECK-DAG: :[[# @LINE + 3]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch{{$}}
; CHECK-DAG: :[[# @LINE + 2]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type{{$}}
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : nosuch3{{$}}
f1 proc a1:nosuch, a2:dword, a3:nosuch3
 mov eax, a1
 mov eax, a2
 ret
f1 endp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : a1{{$}}
f2 proc a1:dword, a1:byte, a2:dword
 mov eax, a1
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : a2{{$}}
 mov eax, a2
 ret
f2 endp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2129:VARARG parameter must be last parameter{{$}}
f3 proc a1:vararg, a2:dword
 mov eax, a2
 ret
f3 endp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2195:parameter or local cannot have void type{{$}}
f4 proc a1:dword, a2:
 mov eax, a1
 ret
f4 endp
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : v{{$}}
f5 proc v:dword, a2:dword
; CHECK-DAG: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : a2{{$}}
 mov eax, a2
 ret
f5 endp
end
