; ML-MOV-RR: ML64.EXE 14.51 encodes a MOV between registers with 8B /r (r/m first); a store or a load keeps its usual direction.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d %t.obj | FileCheck %s

.code
f proc
  mov eax, ecx
; CHECK:      {{[0-9a-f]+:}} 8b c1 {{.*}}movl{{.*}}%ecx, %eax
  mov rcx, rdx
; CHECK-NEXT: {{[0-9a-f]+:}} 48 8b ca {{.*}}movq{{.*}}%rdx, %rcx
  mov r8d, r9d
; CHECK-NEXT: {{[0-9a-f]+:}} 45 8b c1 {{.*}}movl{{.*}}%r9d, %r8d
  mov dil, sil
; CHECK-NEXT: {{[0-9a-f]+:}} 40 8a fe {{.*}}movb{{.*}}%sil, %dil
  mov [rax], ecx
; CHECK-NEXT: {{[0-9a-f]+:}} 89 08 {{.*}}movl{{.*}}%ecx, (%rax)
  mov eax, [rax]
; CHECK-NEXT: {{[0-9a-f]+:}} 8b 00 {{.*}}movl{{.*}}(%rax), %eax
  ret
; CHECK-NEXT: {{[0-9a-f]+:}} c3 {{.*}}retq
f endp
end
