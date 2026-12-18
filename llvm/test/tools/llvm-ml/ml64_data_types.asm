; ML64.EXE 14.51: a negative DUP count of unnamed data of a type is one copy,
; ZMMWORD has 64 bytes, OWORD takes a decimal number of 80 bits, FWORD a number
; of more than 32 bits.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s

; CHECK:      0000 07080000 00000000 00ffffff ffffffff
; CHECK-NEXT: 0010 ffffff00 00000000 00020000 00010000
; CHECK-NEXT: 0020 00000000 00000000 00000000 00000000
; CHECK-NEXT: 0030 00000000 00000000 00000000 00000000
; CHECK-NEXT: 0040 00000000 00000000 00000000 00000000
; CHECK-NEXT: 0050 00000000 00000000 00000000 000000
.data
byte -2 dup (7)
qword -1 dup (8)
oword 1208925819614629174706175
df 4294967298
zmmword ?
end
