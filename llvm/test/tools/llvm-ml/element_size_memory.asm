; Packed instructions take memory of the size of an element for the whole
; operand. Bytes: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s '--section=.text$mn' %t64.obj | FileCheck %s

.code
 paddb xmm1, byte ptr [rbx]
 psadbw xmm1, byte ptr [rbx]
 pshufb xmm1, byte ptr [rbx]
 aesenc xmm1, byte ptr [rbx]
 paddw xmm1, word ptr [rbx]
 packuswb xmm1, word ptr [rbx]
 pmulhuw xmm1, word ptr [rbx]
 pabsw xmm1, word ptr [rbx]
 movups xmm1, dword ptr [rbx]
 addps xmm1, dword ptr [rbx]
 cvtdq2ps xmm1, dword ptr [rbx]
 paddd xmm1, dword ptr [rbx]
 andps xmm1, dword ptr [rbx]
 pmulld xmm1, dword ptr [rbx]
 movupd xmm1, qword ptr [rbx]
 addpd xmm1, qword ptr [rbx]
 paddq xmm1, qword ptr [rbx]
 pslld xmm1, qword ptr [rbx]
 psrlq xmm1, qword ptr [rbx]
 pshufd xmm1, dword ptr [rbx], 5
 shufps xmm1, dword ptr [rbx], 5
 movups dword ptr [rbx], xmm1
 paddd mm1, dword ptr [rbx]
 vaddps ymm1, ymm2, dword ptr [rbx]
 vaddpd zmm1, zmm2, qword ptr [rbx]
 vpslld ymm1, ymm2, qword ptr [rbx]
 vfmadd231ps xmm1, xmm2, dword ptr [rbx]
 vpxor xmm1, xmm2, byte ptr [rbx]
 vinsertf128 ymm1, ymm2, dword ptr [rbx], 1
end

; CHECK:      Contents of section .text$mn:
; CHECK-NEXT: 0000 660ffc0b 660ff60b 660f3800 0b660f38
; CHECK-NEXT: 0010 dc0b660f fd0b660f 670b660f e40b660f
; CHECK-NEXT: 0020 381d0b0f 100b0f58 0b0f5b0b 660ffe0b
; CHECK-NEXT: 0030 0f540b66 0f38400b 660f100b 660f580b
; CHECK-NEXT: 0040 660fd40b 660ff20b 660fd30b 660f700b
; CHECK-NEXT: 0050 050fc60b 050f110b 0ffe0bc5 ec580b62
; CHECK-NEXT: 0060 f1ed4858 0bc5edf2 0bc4e269 b80bc5e9
; CHECK-NEXT: 0070 ef0bc4e3 6d180b01
