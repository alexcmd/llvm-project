; /Cp is OPTION CASEMAP:NONE, /Cx (the default) CASEMAP:NOTPUBLIC.

; RUN: llvm-ml64 /c /quiet /Cp %s /Fo %t.obj 2>&1 | count 0
; RUN: llvm-readobj --symbols %t.obj | FileCheck %s
; RUN: not llvm-ml64 /c /Cx %s /Fo %t2.obj 2>&1 | FileCheck %s --check-prefix=REDEF
; RUN: not llvm-ml64 /c /Cp /Cx %s /Fo %t2.obj 2>&1 | FileCheck %s --check-prefix=REDEF
; RUN: not llvm-ml64 /c /Cu %s /Fo %t2.obj 2>&1 | FileCheck %s --check-prefixes=CU,REDEF

; CHECK-DAG: Name: Proc1
; CHECK-DAG: Name: proc1
; CU: MASM : warning A4018:invalid command-line option : /Cu
; REDEF: error: A2005:symbol redefinition

.code
Proc1 PROC
 ret
Proc1 ENDP
proc1 PROC
 ret
proc1 ENDP
END
