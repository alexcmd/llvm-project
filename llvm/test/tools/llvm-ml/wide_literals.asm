; Literals of more than 64 bits.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.data
oword 10000000000000000h
oword 0123456789abcdef0fedcba9876543210h, -1, 5
tbyte 123456789abcdef01234h
fword 123456789abch, -1
dt 18446744073709551616
end

; CHECK-DATA:      0000 00000000 00000000 01000000 00000000 ................
; CHECK-DATA-NEXT: 0010 10325476 98badcfe f0debc9a 78563412 .2Tv........xV4.
; CHECK-DATA-NEXT: 0020 ffffffff ffffffff ffffffff ffffffff ................
; CHECK-DATA-NEXT: 0030 05000000 00000000 00000000 00000000 ................
; CHECK-DATA-NEXT: 0040 3412f0de bc9a7856 3412bc9a 78563412 4.....xV4...xV4.
; CHECK-DATA-NEXT: 0050 ffffffff ffff0000 00000000 00000100 ................
