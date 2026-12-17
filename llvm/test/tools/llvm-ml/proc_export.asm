; PROC EXPORT: a linker directive with the decorated name. (IFDEF knows the
; names of this file, too.)

; RUN: llvm-ml /nologo /c /Fo %t.obj %s
; RUN: llvm-readobj --coff-directives %t.obj | FileCheck %s

.686
.model flat, stdcall
T1 TYPEDEF dword
R1 RECORD fd1:3
S1 STRUCT
 a dword ?
S1 ENDS
.code
f PROC EXPORT p1:dword
 LOCAL x:dword
 ret
IFNDEF p1
 .err
ENDIF
IFNDEF x
 .err
ENDIF
f ENDP
IFDEF x
 .err
ENDIF
IFNDEF T1
 .err
ENDIF
IFNDEF fd1
 .err
ENDIF
IFNDEF S1.a
 .err
ENDIF
OPTION PROC:EXPORT
g PROC C
 ret
g ENDP
h PROC PRIVATE
 ret
h ENDP
END

; CHECK: Directive(s): /EXPORT:_f@4 /EXPORT:_g {{$}}
