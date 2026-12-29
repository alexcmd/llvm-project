; MASM-NESTED: a STRUCT or UNION in another one, as ML64.EXE 14.51 lays it out.
; Without a name, each of its fields is aligned for itself in the parent; with a
; name it is not aligned (unless it has a structure in it); neither is padded.

; RUN: llvm-ml64 -filetype=s %s /Fo - | FileCheck %s

n1 STRUCT 4
 a1 BYTE ?
 UNION
  u1 BYTE ?
  u2 QWORD ?
 ENDS
 c1 BYTE ?
 STRUCT nn
  n1a BYTE ?
  n2a DWORD ?
  n3a BYTE ?
 ENDS
 d1 BYTE ?
n1 ENDS
m1 STRUCT 8
 a1 BYTE ?
 UNION
  u1 BYTE ?
  u2 QWORD ?
 ENDS
 c1 BYTE ?
 STRUCT nn
  n1a BYTE ?
  n2a DWORD ?
  n3a BYTE ?
 ENDS
 d1 BYTE ?
m1 ENDS

.data
four DWORD SIZEOF n1, n1.u1, n1.u2, n1.c1, n1.nn, n1.nn.n2a, n1.nn.n3a, n1.d1
eight DWORD SIZEOF m1, m1.u1, m1.u2, m1.c1, m1.nn, m1.nn.n2a, m1.nn.n3a, m1.d1

; CHECK-LABEL: four:
; CHECK-NEXT: .long 24
; CHECK-NEXT: .long 1
; CHECK-NEXT: .long 4
; CHECK-NEXT: .long 12
; CHECK-NEXT: .long 13
; CHECK-NEXT: .long 17
; CHECK-NEXT: .long 21
; CHECK-NEXT: .long 22
; CHECK-LABEL: eight:
; CHECK-NEXT: .long 32
; CHECK-NEXT: .long 1
; CHECK-NEXT: .long 8
; CHECK-NEXT: .long 16
; CHECK-NEXT: .long 17
; CHECK-NEXT: .long 21
; CHECK-NEXT: .long 25
; CHECK-NEXT: .long 26

END
