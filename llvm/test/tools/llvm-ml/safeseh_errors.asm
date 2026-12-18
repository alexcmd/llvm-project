; .SAFESEH takes a PROC in a code segment, an EXTERN code label or a PROTO
; (A2216 for anything else, also when it is not defined), one name only.
; ML.EXE puts A2216 on the statement before the .SAFESEH line.
; ML64.EXE has no .SAFESEH. As ML.EXE 14.51 and ML64.EXE 14.51 say.

; RUN: not llvm-ml /nologo /c /safeseh /Fo %t.obj %s 2>&1 | FileCheck %s --implicit-check-not=error:
; RUN: not llvm-ml64 /nologo /c /Fo %t64.obj %s 2>&1 | FileCheck %s --check-prefix=X64 --implicit-check-not=error:

ifdef rax
.code
h1 proc
 ret
h1 endp
.safeseh h1
; X64: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2008:syntax error : .
else
.686p
.model flat, c
extern ehd:dword
x1 equ 5
.data
d1 dd 0
dp proc
 ret
dp endp
.code
h1 proc
 ret
h1 endp
lb1:
 ret
lf label far
; The syntax errors come first; the handlers are checked at the end.
.safeseh
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:9: error: A2008:syntax error : in directive
.safeseh 5
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:10: error: A2008:syntax error : integer
.safeseh h1, h1
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:12: error: A2008:syntax error : ,
.safeseh "x"
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:10: error: A2008:syntax error : x
.safeseh [h1]
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:10: error: A2008:syntax error : [
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : d1
.safeseh d1
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : dp
.safeseh dp
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : lb1
.safeseh lb1
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : lf
.safeseh lf
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : ehd
.safeseh ehd
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : x1
.safeseh x1
 nop
; CHECK: safeseh_errors.asm:[[#@LINE-1]]:1: error: A2216:.SAFESEH argument must be a PROC in an executable segment : nowhere
.safeseh nowhere
endif
end
