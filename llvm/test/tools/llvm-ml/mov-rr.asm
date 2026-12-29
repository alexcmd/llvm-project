; ML-MOV-RR: ML64.EXE 14.51 encodes a MOV between registers with 8B /r (r/m first); a store or a load keeps its usual direction.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s
; RUN: llvm-objdump -d %t.obj | FileCheck %s

.code
f proc
  mov eax, ecx
  mov rcx, rdx
  mov r8d, r9d
  mov dil, sil
  mov [rax], ecx
  mov eax, [rax]
  ret
f endp
end
