; The padding in code, and the type of an empty procedure (it takes no
; space). Values: ML.EXE 14.51.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK

.686
.model flat
.code
empty proc
empty endp
nop
align 16
x proc
  ret
align 4
  ret
align 8
x endp
align 16
nop
end

; CHECK:      00000000 <empty>:
; CHECK-NEXT: 0: 90 nop
; CHECK-NEXT: 1: 8d a4 24 00 00 00 00 lea esp, [esp]
; CHECK-NEXT: 8: 8d a4 24 00 00 00 00 lea esp, [esp]
; CHECK-NEXT: f: 90 nop
; CHECK:      00000010 <x>:
; CHECK-NEXT: 10: c3 ret
; CHECK-NEXT: 11: 8d 49 00 lea ecx, [ecx]
; CHECK-NEXT: 14: c3 ret
; CHECK-NEXT: 15: 8d 49 00 lea ecx, [ecx]
; CHECK-NEXT: 18: 8d a4 24 00 00 00 00 lea esp, [esp]
; CHECK-NEXT: 1f: 90 nop
; CHECK-NEXT: 20: 90 nop
