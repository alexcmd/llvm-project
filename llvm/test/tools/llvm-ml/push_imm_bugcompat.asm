; ML64-BUG(push-imm32): ML64.EXE writes PUSH of a number whose magnitude has
; 32 bits with its low 32 bits, sign-extended (PUSH 80000000h pushes
; 0FFFFFFFF80000000h). llvm-ml does so under /ml64-bugcompat only and is
; otherwise an error; LOW32 and HIGH32 (a DWORD) are taken in any case.
; Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-bugcompat /Fo %t.obj %s
; RUN: llvm-objdump -d --x86-asm-syntax=intel %t.obj | FileCheck %s
; RUN: not llvm-ml64 /nologo /c /Fo %t2.obj %s 2>&1 | FileCheck %s --check-prefix=ERR

.code
 push 80000000h
 push 0ffffffffh
 push -80000001h
 push -0ffffffffh
 push low32 -1
 push high32 -1
 push -80000000h
end

; CHECK:      68 00 00 00 80 push -0x80000000
; CHECK-NEXT: 6a ff          push -0x1
; CHECK-NEXT: 68 ff ff ff 7f push 0x7fffffff
; CHECK-NEXT: 6a 01          push 0x1
; CHECK-NEXT: 68 ff ff ff ff push -0x1
; CHECK-NEXT: 68 ff ff ff ff push -0x1
; CHECK-NEXT: 68 00 00 00 80 push -0x80000000

; ERR-COUNT-4: error:
; ERR-NOT:     error:
