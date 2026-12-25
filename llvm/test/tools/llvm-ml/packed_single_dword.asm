; ML.EXE takes a DWORD in memory for the operand of these instructions. Values:
; ML64.EXE 14.51 and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s --section='.text$mn' %t64.obj | FileCheck %s --check-prefix=CHECK64
; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t32.obj %s
; RUN: llvm-objdump -s --section='.text$mn' %t32.obj | FileCheck %s --check-prefix=CHECK32

ifndef rax
.686
.xmm
.model flat, c
endif
.code
 movups xmm0, dword ptr [ebx]
 movaps xmm0, dword ptr [ebx]
 addps xmm0, dword ptr [ebx]
 subps xmm0, dword ptr [ebx]
 mulps xmm0, dword ptr [ebx]
 divps xmm0, dword ptr [ebx]
 minps xmm0, dword ptr [ebx]
 maxps xmm0, dword ptr [ebx]
 sqrtps xmm0, dword ptr [ebx]
 rcpps xmm0, dword ptr [ebx]
 rsqrtps xmm0, dword ptr [ebx]
 andps xmm0, dword ptr [ebx]
 andnps xmm0, dword ptr [ebx]
 orps xmm0, dword ptr [ebx]
 xorps xmm0, dword ptr [ebx]
 unpcklps xmm0, dword ptr [ebx]
 unpckhps xmm0, dword ptr [ebx]
 movsldup xmm0, dword ptr [ebx]
 haddps xmm0, dword ptr [ebx]
 cvtps2dq xmm0, dword ptr [ebx]
 cvtdq2ps xmm0, dword ptr [ebx]
 paddd xmm0, dword ptr [ebx]
 shufps xmm0, dword ptr [ebx], 1
 cmpps xmm0, real4 ptr [ebx], 1
 movups dword ptr [ebx], xmm0
 movaps dword ptr [ebx], xmm0
 movntps dword ptr [ebx], xmm0
end

; CHECK64:      Contents of section .text$mn:
; CHECK64-NEXT: 0000 670f1003 670f2803 670f5803 670f5c03
; CHECK64-NEXT: 0010 670f5903 670f5e03 670f5d03 670f5f03
; CHECK64-NEXT: 0020 670f5103 670f5303 670f5203 670f5403
; CHECK64-NEXT: 0030 670f5503 670f5603 670f5703 670f1403
; CHECK64-NEXT: 0040 670f1503 f3670f12 03f2670f 7c036667
; CHECK64-NEXT: 0050 0f5b0367 0f5b0366 670ffe03 670fc603
; CHECK64-NEXT: 0060 01670fc2 0301670f 1103670f 2903670f
; CHECK64-NEXT: 0070 2b03
; CHECK32:      Contents of section .text$mn:
; CHECK32-NEXT: 0000 0f10030f 28030f58 030f5c03 0f59030f
; CHECK32-NEXT: 0010 5e030f5d 030f5f03 0f51030f 53030f52
; CHECK32-NEXT: 0020 030f5403 0f55030f 56030f57 030f1403
; CHECK32-NEXT: 0030 0f1503f3 0f1203f2 0f7c0366 0f5b030f
; CHECK32-NEXT: 0040 5b03660f fe030fc6 03010fc2 03010f11
; CHECK32-NEXT: 0050 030f2903 0f2b03
