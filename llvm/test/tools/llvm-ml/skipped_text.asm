; RUN: llvm-ml64 -filetype=s %s /Fo - 2>&1 | FileCheck %s

; The text of ECHO and %OUT, of a skipped line and of a line in a macro body
; needs no partner for a quote (ML64.EXE 14.51, observed; listing.inc has such
; lines).

IF 0
%out it's "skipped
 this isn't code ( " <
ECHO nor "this
IF 1
%out can't
ENDIF
ELSE
first EQU 1
ENDIF

; CHECK: it's here
; CHECK-NEXT: {{^}}say "it{{$}}
; CHECK-NEXT: {{^}}"a{{$}}
; CHECK-NEXT: {{^}}one two{{$}}
; CHECK-NEXT: {{^}}not foo{{$}}
; CHECK-NEXT: {{^}}but bar's{{$}}
; CHECK-NEXT: {{^}}arg 5 it's{{$}}
; CHECK-NEXT: {{^}}twice'{{$}}
; CHECK-NEXT: {{^}}twice'{{$}}
%out it's here
ECHO   say "it   ; a comment
%OUT "a;b"
ECHO one \
     two
foo TEXTEQU <bar>
%out not foo
%ECHO but foo's
m MACRO a
%out arg a it's
IF 0
 isn't
ENDIF
ENDM
m 5
REPT 2
%out twice'
ENDM

; The lines after them are assembled.
; CHECK: f:
; CHECK: mov eax, 1
.code
f PROC
 mov eax, first
 ret
f ENDP
END
