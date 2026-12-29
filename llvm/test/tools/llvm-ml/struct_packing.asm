; ML-ZP: /Zp<n> is the alignment of the structures that do not give one; their end
; is not padded (as ML64.EXE 14.51), unless a field is a structure.

; RUN: llvm-ml64 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP1
; RUN: llvm-ml64 /Zp -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP1
; RUN: llvm-ml64 /Zp1 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP1
; RUN: llvm-ml64 /Zp2 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP2
; RUN: llvm-ml64 /Zp4 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP4
; RUN: llvm-ml64 /Zp8 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP8
; RUN: llvm-ml64 /Zp /Zp8 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP8
; RUN: llvm-ml64 /Zp16 -filetype=s %s /Fo - | FileCheck %s --check-prefix=ZP16
; A value that is not one of these: /Zp1 and a warning; one that is no number.
; RUN: llvm-ml64 /Zp3 -filetype=s %s /Fo - | FileCheck %s --check-prefixes=BAD,ZP1
; RUN: not llvm-ml64 /WX /Zp3 -filetype=s %s /Fo - | FileCheck %s --check-prefix=BAD --implicit-check-not=sizes:
; RUN: not llvm-ml64 /Zp8x -filetype=s %s /Fo - | FileCheck %s --check-prefix=NAN
; BAD: MASM : warning A4008:invalid command-line option value, default is used : /Zp{{$}}
; NAN: MASM : fatal error A1013:invalid numerical command-line argument : /Zp{{$}}

Str1 STRUCT
 fa BYTE 1
 fb QWORD 2
 fc WORD 3
Str1 ENDS
Str2 STRUCT 2
 ga BYTE 1
 gb QWORD 2
Str2 ENDS
Str3 STRUCT 8
 ha BYTE 1
 hb QWORD 2
 hc WORD 3
Str3 ENDS
Str4 STRUCT
 ia BYTE ?
 ib Str1 <>
Str4 ENDS

.data
sizes DWORD SIZEOF Str1, Str1.fb, Str1.fc, SIZEOF Str2, SIZEOF Str3, SIZEOF Str4, Str4.ib
; ZP1-LABEL: sizes:
; ZP1-NEXT: .long 11
; ZP1-NEXT: .long 1
; ZP1-NEXT: .long 9
; ZP1-NEXT: .long 10
; ZP1-NEXT: .long 24
; ZP1-NEXT: .long 12
; ZP1-NEXT: .long 1
; ZP2-LABEL: sizes:
; ZP2-NEXT: .long 12
; ZP2-NEXT: .long 2
; ZP2-NEXT: .long 10
; ZP2-NEXT: .long 10
; ZP2-NEXT: .long 24
; ZP2-NEXT: .long 14
; ZP2-NEXT: .long 2
; ZP4-LABEL: sizes:
; ZP4-NEXT: .long 14
; ZP4-NEXT: .long 4
; ZP4-NEXT: .long 12
; ZP4-NEXT: .long 10
; ZP4-NEXT: .long 24
; ZP4-NEXT: .long 20
; ZP4-NEXT: .long 4
; ZP8-LABEL: sizes:
; ZP8-NEXT: .long 18
; ZP8-NEXT: .long 8
; ZP8-NEXT: .long 16
; ZP8-NEXT: .long 10
; ZP8-NEXT: .long 24
; ZP8-NEXT: .long 32
; ZP8-NEXT: .long 8
; ZP16-LABEL: sizes:
; ZP16-NEXT: .long 18
; ZP16-NEXT: .long 8
; ZP16-NEXT: .long 16
; ZP16-NEXT: .long 10
; ZP16-NEXT: .long 24
; ZP16-NEXT: .long 32
; ZP16-NEXT: .long 8

END
