; What is defined later is known from a first pass over the file.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.data
dd size1 * 2

.code
mov eax, size1
add ebx, size1
mov word ptr [rbx], size1 + 1
mov later, 5
mov eax, text1
p1 proc
  jmp same
  nop
same:
  ret
p1 endp
p2 proc
  jmp same
same:
  ret
p2 endp

.data
Pair struct
  x dw ?
  y dd ?
Pair ends
later dw 0
second Pair <3, 4>
size1 equ 3
text1 equ <9>
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: b8 03 00 00 00 mov eax, 0x3
; CHECK-NEXT: 5: 83 c3 03 add ebx, 0x3
; CHECK-NEXT: 8: 66 c7 03 04 00 mov word ptr [rbx], 0x4
; CHECK-NEXT: d: 66 c7 05 00 00 00 00 05 00 mov word ptr [rip], 0x5 # 0x16 <.text$mn+0x16>
; CHECK-NEXT: 0000000000000010: IMAGE_REL_AMD64_REL32_2 later
; CHECK-NEXT: 16: b8 09 00 00 00 mov eax, 0x9
; CHECK:      000000000000001b <p1>:
; CHECK-NEXT: 1b: eb 01 jmp 0x1e <p1+0x3>
; CHECK-NEXT: 1d: 90 nop
; CHECK-NEXT: 1e: c3 ret
; CHECK:      000000000000001f <p2>:
; CHECK-NEXT: 1f: eb 00 jmp 0x21 <p2+0x2>
; CHECK-NEXT: 21: c3 ret
; CHECK-DATA:      0000 06000000 00000300 04000000 ............
