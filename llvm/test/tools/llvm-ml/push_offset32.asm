; RUN: llvm-ml -m32 -filetype=obj %s /Fo %t.obj
; RUN: llvm-objdump -dr --no-show-raw-insn %t.obj | FileCheck %s

; ML.EXE: push OFFSET is 68 imm32 with a DIR32 relocation.

.386
.model flat

.data
val DWORD 5

.code

_f PROC
  push OFFSET val
  push OFFSET _f
  pop eax
  pop eax
  ret
_f ENDP

; CHECK-LABEL: <_f>:
; CHECK:      pushl
; CHECK-NEXT: IMAGE_REL_I386_DIR32 val
; CHECK-NEXT: pushl
; CHECK-NEXT: IMAGE_REL_I386_DIR32 _f
; CHECK-NEXT: popl %eax

END
