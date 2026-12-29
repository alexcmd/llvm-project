; 'type BCST memory': one element for each one of the vector. Bytes: ML64.EXE
; 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s '--section=.text$mn' %t64.obj | FileCheck %s

.code
 vaddps zmm1, zmm2, dword bcst [rax]
 vaddps ymm1, ymm2, dword bcst [rax]
 vaddps xmm1, xmm2, dword bcst [rax]
 vaddpd zmm1, zmm2, qword bcst [rax+64]
 vpaddd zmm1 {k1}, zmm2, dword bcst [rax+4]
 vcvtpd2ps ymm1, qword bcst [rax]
 vcvtpd2ps xmm1, qword bcst [rax]
 vcvtps2pd zmm1, dword bcst [rax]
end

; CHECK:      Contents of section .text$mn:
; CHECK-NEXT: 0000 62f16c58 580862f1 6c385808 62f16c18
; CHECK-NEXT: 0010 580862f1 ed585848 0862f16d 59fe4801
; CHECK-NEXT: 0020 62f1fd58 5a0862f1 fd185a08 62f17c58
; CHECK-NEXT: 0030 5a08
