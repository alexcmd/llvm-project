; .386 before .MODEL gives the segments an alignment of 4. Values: ML.EXE
; 14.51.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

.386
.model flat
.data
db 1
.code
p1 proc
  nop
align 4
  ret
p1 endp
end

; CHECK:      00000000 <p1>:
; CHECK-NEXT: 0: 90 nop
; CHECK-NEXT: 1: 8d 49 00 lea ecx, [ecx]
; CHECK-NEXT: 4: c3 ret
; CHECK-DATA:      0000 01 .
