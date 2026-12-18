; Constants have a sign and a magnitude of 64 bits, as in ML64.EXE, and are
; computed in the same way in data, equates and operands.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.data
; Precedence: HIGH..., then * / MOD SHL SHR, + -, comparisons, NOT, AND, OR XOR.
dq 2 + 3 * 4 shl 1, 7 mod 4 * 2, high 1234h * 2, low 1234h + 1
dq not 5 eq 5, 1 or 2 and 4, 1 xor 3 or 4, - 3 * 2, +5, - -5, not not 5
; SHR is logical; a count of 64 does nothing, a larger one gives 0.
dq -8 shr 1, 1 shl 63, 5 shl 64, 5 shl 65, 5 shr 64, 5 shr 65
; The sign of MOD, the sign and the magnitude.
dq -7 mod 3, 7 mod -3, -7 mod -3, -8000000000000000h / -1
dq 0ffffffffffffffffh / 2, 0ffffffffffffffffh gt 1, 8000000000000000h lt 0
dq -1 lt 0, -1 eq 0ffffffffffffffffh
; The parts of a number.
dq high 1234h, low 1234h, highword 12345678h, lowword 12345678h
dq high32 123456789abcdef0h, low32 123456789abcdef0h, high low 1234h
dd low32 -1
db low 1234h, high 1234h, 3 eq 3, 3 ne 3

mod1 = -7 mod 3
part equ highword 12345678h
text equ part + a
dq mod1, part

a dd 0

.code
mov rax, +5
mov rax, - -5
mov rax, not not 5
mov eax, 7 mod 4 * 2
mov eax, high 1234h
mov ecx, highword 12345678h + 1
mov rdx, high32 123456789abcdef0h
mov rax, 0ffffffffffffffffh / 2
mov eax, dword ptr [rbx + 4 shr 1]
mov eax, dword ptr [rbx + rcx * (2 shl 1) + low 1234h]
; An operator gives its result a size, and that a long immediate.
add ebx, low 5
add ebx, 5
push low 5
push low32 5
ret
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: 48 c7 c0 05 00 00 00 mov rax, 0x5
; CHECK-NEXT: 7: 48 c7 c0 05 00 00 00 mov rax, 0x5
; CHECK-NEXT: e: 48 c7 c0 05 00 00 00 mov rax, 0x5
; CHECK-NEXT: 15: b8 06 00 00 00 mov eax, 0x6
; CHECK-NEXT: 1a: b8 12 00 00 00 mov eax, 0x12
; CHECK-NEXT: 1f: b9 35 12 00 00 mov ecx, 0x1235
; CHECK-NEXT: 24: 48 c7 c2 78 56 34 12 mov rdx, 0x12345678
; CHECK-NEXT: 2b: 48 b8 ff ff ff ff ff ff ff 7f movabs rax, 0x7fffffffffffffff
; CHECK-NEXT: 35: 8b 43 02 mov eax, dword ptr [rbx + 0x2]
; CHECK-NEXT: 38: 8b 44 8b 34 mov eax, dword ptr [rbx + 4*rcx + 0x34]
; CHECK-NEXT: 3c: 81 c3 05 00 00 00 add ebx, 0x5
; CHECK-NEXT: 42: 83 c3 05 add ebx, 0x5
; CHECK-NEXT: 45: 6a 05 push 0x5
; CHECK-NEXT: 47: 68 05 00 00 00 push 0x5
; CHECK-NEXT: 4c: c3 ret
; CHECK-DATA:      0000 1a000000 00000000 06000000 00000000 ................
; CHECK-DATA-NEXT: 0010 24000000 00000000 35000000 00000000 $.......5.......
; CHECK-DATA-NEXT: 0020 00000000 00000000 01000000 00000000 ................
; CHECK-DATA-NEXT: 0030 06000000 00000000 faffffff ffffffff ................
; CHECK-DATA-NEXT: 0040 05000000 00000000 05000000 00000000 ................
; CHECK-DATA-NEXT: 0050 05000000 00000000 fcffffff ffffff7f ................
; CHECK-DATA-NEXT: 0060 00000000 00000080 05000000 00000000 ................
; CHECK-DATA-NEXT: 0070 00000000 00000000 05000000 00000000 ................
; CHECK-DATA-NEXT: 0080 00000000 00000000 ffffffff ffffffff ................
; CHECK-DATA-NEXT: 0090 ffffffff ffffffff 01000000 00000000 ................
; CHECK-DATA-NEXT: 00a0 00000000 00000080 ffffffff ffffff7f ................
; CHECK-DATA-NEXT: 00b0 ffffffff ffffffff 00000000 00000000 ................
; CHECK-DATA-NEXT: 00c0 ffffffff ffffffff ffffffff ffffffff ................
; CHECK-DATA-NEXT: 00d0 12000000 00000000 34000000 00000000 ........4.......
; CHECK-DATA-NEXT: 00e0 34120000 00000000 78560000 00000000 4.......xV......
; CHECK-DATA-NEXT: 00f0 78563412 00000000 f0debc9a 00000000 xV4.............
; CHECK-DATA-NEXT: 0100 00000000 00000000 ffffffff 3412ff00 ............4...
; CHECK-DATA-NEXT: 0110 ffffffff ffffffff 34120000 00000000 ........4.......
; CHECK-DATA-NEXT: 0120 00000000 ....
