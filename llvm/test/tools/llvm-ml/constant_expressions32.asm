; Constant expressions of the 32-bit assembler. Values: ML.EXE 14.51.

; RUN: llvm-ml /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s

.686
.model flat
.data
 dd 0ffffffffh shr 4
 dd 1 shl 31
 dd 7 mod -4
 dd -7 mod 4
 dd -7 mod -4
 dd -7/2
 dd -1 / 2
 dd 0ffffffffh / 2
 dd 0ffffffffh mod 10
 dd not 1 + 1
 dd 1 or 2 and 4
 dd 1 shl 2 + 1
 dd -1 gt 1
 dd 0ffffffffh gt 1
 dd 0ffffffffh eq -1
 dd 80000000h lt 0
 dd high 1234h
 dd low 1234h
 dd highword 12345678h
 dd lowword 12345678h
 dd high32 1
 dd low32 1
 dd high -1
 dd low -1234h
 dd -low 1234h
; The same expressions as constants of = .
c0 = 0ffffffffh shr 4
c1 = 1 shl 31
c2 = 7 mod -4
c3 = -7 mod 4
c4 = -7 mod -4
c5 = -7/2
c6 = -1 / 2
c7 = 0ffffffffh / 2
c8 = 0ffffffffh mod 10
c9 = not 1 + 1
c10 = 1 or 2 and 4
c11 = 1 shl 2 + 1
c12 = -1 gt 1
c13 = 0ffffffffh gt 1
c14 = 0ffffffffh eq -1
c15 = 80000000h lt 0
c16 = high 1234h
c17 = low 1234h
c18 = highword 12345678h
c19 = lowword 12345678h
c20 = high32 1
c21 = low32 1
c22 = high -1
c23 = low -1234h
c24 = -low 1234h
 dd c0
 dd c1
 dd c2
 dd c3
 dd c4
 dd c5
 dd c6
 dd c7
 dd c8
 dd c9
 dd c10
 dd c11
 dd c12
 dd c13
 dd c14
 dd c15
 dd c16
 dd c17
 dd c18
 dd c19
 dd c20
 dd c21
 dd c22
 dd c23
 dd c24
; Bytes and words.
 db high 1234h, low 1234h, low -1, high -1, low (not 5)
 dw highword 12345678h, lowword 12345678h, lowword -5, 7 mod -4
end

; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 ffffff0f 00000080 fdffffff fdffffff
; CHECK-NEXT: 0010 03000000 fdffffff 00000000 ffffff7f
; CHECK-NEXT: 0020 05000000 fdffffff 01000000 05000000
; CHECK-NEXT: 0030 00000000 ffffffff 00000000 00000000
; CHECK-NEXT: 0040 12000000 34000000 34120000 78560000
; CHECK-NEXT: 0050 00000000 01000000 ff000000 cc000000
; CHECK-NEXT: 0060 ccffffff ffffff0f 00000080 fdffffff
; CHECK-NEXT: 0070 fdffffff 03000000 fdffffff 00000000
; CHECK-NEXT: 0080 ffffff7f 05000000 fdffffff 01000000
; CHECK-NEXT: 0090 05000000 00000000 ffffffff 00000000
; CHECK-NEXT: 00a0 00000000 12000000 34000000 34120000
; CHECK-NEXT: 00b0 78560000 00000000 01000000 ff000000
; CHECK-NEXT: 00c0 cc000000 ccffffff 1234ffff fa341278
; CHECK-NEXT: 00d0 56fbfffd ff
