; OPTION CASEMAP takes NONE, NOTPUBLIC or ALL (ML64.EXE: no ALL), after a
; colon. With CASEMAP:NONE a name in another case is another name. As ML.EXE
; 14.51 and ML64.EXE 14.51 say.

; RUN: not llvm-ml /nologo /c /Fo %t.obj %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml64 /nologo /c /Fo %t64.obj %s 2>&1 | FileCheck %s --check-prefixes=CHECK,X64 --implicit-check-not=error:

ifndef rax
.686p
.model flat, c
endif
option casemap:xyz
; CHECK: casemap_errors.asm:[[#@LINE-1]]:16: error: A2008:syntax error : xyz
option casemap
; CHECK: casemap_errors.asm:[[#@LINE-1]]:15: error: A2008:syntax error : in directive
ifdef rax
option casemap:all
; X64: casemap_errors.asm:[[#@LINE-1]]:16: error: A2008:syntax error : all
endif
option casemap:none
.code
Foo proc
 ret
Foo endp
 call foo
; CHECK: casemap_errors.asm:[[#@LINE-1]]:7: error: A2006:undefined symbol : foo
end
