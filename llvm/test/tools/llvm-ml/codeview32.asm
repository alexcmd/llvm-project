; F171: /Zi on 32-bit x86.
; RUN: llvm-ml -m32 /nologo /c /Zi /Fo %t.obj %s
; RUN: llvm-pdbutil dump -l -symbols %t.obj | FileCheck %s

.386
.model flat, C
.code
cf PROC
  mov eax, 1
  ret
cf ENDP
END

; CHECK: codeview32.asm (SHA-256:
; CHECK-NEXT: 0000:00000000-00000006, line/addr entries = 3
; CHECK-NEXT: 8 00000000 9 00000000 10 00000005
; CHECK: machine = intel 80386
; CHECK: S_GPROC32 {{.*}} `cf`
; CHECK-NEXT: code size = 6
