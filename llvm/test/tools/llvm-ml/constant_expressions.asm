; Constant expressions in data and in '=': SHR of a negative number, MOD,
; precedence, HIGH, LOW, HIGHWORD, LOWWORD, HIGH32 and LOW32 (computed with a
; sign and a 64-bit magnitude). Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s

.data
 dq -1 shr 1
 dq -1 shr 63
 dq -8 shr 1
 dq 1 shl 63
 dq 1 shl 64
 dq 7 mod 4
 dq 7 mod -4
 dq -7 mod 4
 dq -7 mod -4
 dq -7/2
 dq 7/-2
 dq 0ffffffffffffffffh / 2
 dq 0ffffffffffffffffh mod 10
 dq not 1 + 1
 dq not 1 and 3
 dq not 0 shr 4
 dq 1 or 2 and 4
 dq 1 xor 3 or 2
 dq 1 shl 2 + 1
 dq 8 / 2 mod 3
 dq 7 mod 4 * 2
 dq 2+3*4
 dq 10-3-2
 dq 1 + 2 eq 3
 dq 3 and 1 + 1
 dq 1 eq 1 and 1 ne 2
 dq -1 gt 1
 dq 0ffffffffffffffffh gt 1
 dq 8000000000000000h lt 0
 dq -1 lt 1
 dq high 1234h
 dq low 1234h
 dq highword 12345678h
 dq lowword 12345678h
 dq high32 123456789ah
 dq low32 123456789ah
 dq high -1
 dq low -1234h
 dq high 1234h + 1
 dq high (1234h+100h)
 dq -low 1234h
 dq high32 -1
 dq low32 -1
 dq highword -5
 dq lowword -5
; The same expressions as constants of = .
c0 = -1 shr 1
c1 = -1 shr 63
c2 = -8 shr 1
c3 = 1 shl 63
c4 = 1 shl 64
c5 = 7 mod 4
c6 = 7 mod -4
c7 = -7 mod 4
c8 = -7 mod -4
c9 = -7/2
c10 = 7/-2
c11 = 0ffffffffffffffffh / 2
c12 = 0ffffffffffffffffh mod 10
c13 = not 1 + 1
c14 = not 1 and 3
c15 = not 0 shr 4
c16 = 1 or 2 and 4
c17 = 1 xor 3 or 2
c18 = 1 shl 2 + 1
c19 = 8 / 2 mod 3
c20 = 7 mod 4 * 2
c21 = 2+3*4
c22 = 10-3-2
c23 = 1 + 2 eq 3
c24 = 3 and 1 + 1
c25 = 1 eq 1 and 1 ne 2
c26 = -1 gt 1
c27 = 0ffffffffffffffffh gt 1
c28 = 8000000000000000h lt 0
c29 = -1 lt 1
c30 = high 1234h
c31 = low 1234h
c32 = highword 12345678h
c33 = lowword 12345678h
c34 = high32 123456789ah
c35 = low32 123456789ah
c36 = high -1
c37 = low -1234h
c38 = high 1234h + 1
c39 = high (1234h+100h)
c40 = -low 1234h
c41 = high32 -1
c42 = low32 -1
c43 = highword -5
c44 = lowword -5
 dq c0
 dq c1
 dq c2
 dq c3
 dq c4
 dq c5
 dq c6
 dq c7
 dq c8
 dq c9
 dq c10
 dq c11
 dq c12
 dq c13
 dq c14
 dq c15
 dq c16
 dq c17
 dq c18
 dq c19
 dq c20
 dq c21
 dq c22
 dq c23
 dq c24
 dq c25
 dq c26
 dq c27
 dq c28
 dq c29
 dq c30
 dq c31
 dq c32
 dq c33
 dq c34
 dq c35
 dq c36
 dq c37
 dq c38
 dq c39
 dq c40
 dq c41
 dq c42
 dq c43
 dq c44
; Bytes and words.
 db high 1234h, low 1234h, low -1, high -1, low (not 5)
 dw highword 12345678h, lowword 12345678h, lowword -5, 7 mod -4
end

; CHECK:      Contents of section .data:
; CHECK-NEXT: 0000 ffffffff ffffff7f 01000000 00000000
; CHECK-NEXT: 0010 fcffffff ffffff7f 00000000 00000080
; CHECK-NEXT: 0020 01000000 00000000 03000000 00000000
; CHECK-NEXT: 0030 fdffffff ffffffff fdffffff ffffffff
; CHECK-NEXT: 0040 03000000 00000000 fdffffff ffffffff
; CHECK-NEXT: 0050 fdffffff ffffffff ffffffff ffffff7f
; CHECK-NEXT: 0060 05000000 00000000 fdffffff ffffffff
; CHECK-NEXT: 0070 02000000 00000000 ffffffff ffffffff
; CHECK-NEXT: 0080 01000000 00000000 02000000 00000000
; CHECK-NEXT: 0090 05000000 00000000 01000000 00000000
; CHECK-NEXT: 00a0 06000000 00000000 0e000000 00000000
; CHECK-NEXT: 00b0 05000000 00000000 ffffffff ffffffff
; CHECK-NEXT: 00c0 02000000 00000000 ffffffff ffffffff
; CHECK-NEXT: 00d0 00000000 00000000 ffffffff ffffffff
; CHECK-NEXT: 00e0 00000000 00000000 ffffffff ffffffff
; CHECK-NEXT: 00f0 12000000 00000000 34000000 00000000
; CHECK-NEXT: 0100 34120000 00000000 78560000 00000000
; CHECK-NEXT: 0110 12000000 00000000 9a785634 00000000
; CHECK-NEXT: 0120 ff000000 00000000 cc000000 00000000
; CHECK-NEXT: 0130 13000000 00000000 13000000 00000000
; CHECK-NEXT: 0140 ccffffff ffffffff ffffffff 00000000
; CHECK-NEXT: 0150 ffffffff 00000000 ffff0000 00000000
; CHECK-NEXT: 0160 fbff0000 00000000 ffffffff ffffff7f
; CHECK-NEXT: 0170 01000000 00000000 fcffffff ffffff7f
; CHECK-NEXT: 0180 00000000 00000080 01000000 00000000
; CHECK-NEXT: 0190 03000000 00000000 fdffffff ffffffff
; CHECK-NEXT: 01a0 fdffffff ffffffff 03000000 00000000
; CHECK-NEXT: 01b0 fdffffff ffffffff fdffffff ffffffff
; CHECK-NEXT: 01c0 ffffffff ffffff7f 05000000 00000000
; CHECK-NEXT: 01d0 fdffffff ffffffff 02000000 00000000
; CHECK-NEXT: 01e0 ffffffff ffffffff 01000000 00000000
; CHECK-NEXT: 01f0 02000000 00000000 05000000 00000000
; CHECK-NEXT: 0200 01000000 00000000 06000000 00000000
; CHECK-NEXT: 0210 0e000000 00000000 05000000 00000000
; CHECK-NEXT: 0220 ffffffff ffffffff 02000000 00000000
; CHECK-NEXT: 0230 ffffffff ffffffff 00000000 00000000
; CHECK-NEXT: 0240 ffffffff ffffffff 00000000 00000000
; CHECK-NEXT: 0250 ffffffff ffffffff 12000000 00000000
; CHECK-NEXT: 0260 34000000 00000000 34120000 00000000
; CHECK-NEXT: 0270 78560000 00000000 12000000 00000000
; CHECK-NEXT: 0280 9a785634 00000000 ff000000 00000000
; CHECK-NEXT: 0290 cc000000 00000000 13000000 00000000
; CHECK-NEXT: 02a0 13000000 00000000 ccffffff ffffffff
; CHECK-NEXT: 02b0 ffffffff 00000000 ffffffff 00000000
; CHECK-NEXT: 02c0 ffff0000 00000000 fbff0000 00000000
; CHECK-NEXT: 02d0 1234ffff fa341278 56fbfffd ff
