; The names of CMPPS and the others with a predicate, and the sizes of their
; memory: an element stands for the whole operand. Bytes: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64.obj %s
; RUN: llvm-objdump -s '--section=.text$mn' %t64.obj | FileCheck %s

.code
 cmpeqps xmm1, xmm2
 cmpeqpd xmm1, xmm2
 cmpeqss xmm1, xmm2
 cmpeqsd xmm1, xmm2
 cmpltps xmm1, xmm2
 cmpltpd xmm1, xmm2
 cmpltss xmm1, xmm2
 cmpltsd xmm1, xmm2
 cmpleps xmm1, xmm2
 cmplepd xmm1, xmm2
 cmpless xmm1, xmm2
 cmplesd xmm1, xmm2
 cmpunordps xmm1, xmm2
 cmpunordpd xmm1, xmm2
 cmpunordss xmm1, xmm2
 cmpunordsd xmm1, xmm2
 cmpneqps xmm1, xmm2
 cmpneqpd xmm1, xmm2
 cmpneqss xmm1, xmm2
 cmpneqsd xmm1, xmm2
 cmpnltps xmm1, xmm2
 cmpnltpd xmm1, xmm2
 cmpnltss xmm1, xmm2
 cmpnltsd xmm1, xmm2
 cmpnleps xmm1, xmm2
 cmpnlepd xmm1, xmm2
 cmpnless xmm1, xmm2
 cmpnlesd xmm1, xmm2
 cmpordps xmm1, xmm2
 cmpordpd xmm1, xmm2
 cmpordss xmm1, xmm2
 cmpordsd xmm1, xmm2
 cmpeqps xmm0, dword ptr [rbx]
 cmpltps xmm0, xmmword ptr [rbx]
 cmpeqpd xmm0, qword ptr [rbx]
 cmpeqss xmm0, dword ptr [rbx]
 cmpeqsd xmm0, qword ptr [rbx]
 vcmpeqps xmm1, xmm2, xmm3
 vcmpeqpd ymm1, ymm2, ymm3
 vcmpeqss xmm1, xmm2, xmm3
 vcmpeqsd xmm1, xmm2, xmm3
 vcmpltps xmm1, xmm2, xmm3
 vcmpltpd ymm1, ymm2, ymm3
 vcmpltss xmm1, xmm2, xmm3
 vcmpltsd xmm1, xmm2, xmm3
 vcmpleps xmm1, xmm2, xmm3
 vcmplepd ymm1, ymm2, ymm3
 vcmpless xmm1, xmm2, xmm3
 vcmplesd xmm1, xmm2, xmm3
 vcmpunordps xmm1, xmm2, xmm3
 vcmpunordpd ymm1, ymm2, ymm3
 vcmpunordss xmm1, xmm2, xmm3
 vcmpunordsd xmm1, xmm2, xmm3
 vcmpneqps xmm1, xmm2, xmm3
 vcmpneqpd ymm1, ymm2, ymm3
 vcmpneqss xmm1, xmm2, xmm3
 vcmpneqsd xmm1, xmm2, xmm3
 vcmpnltps xmm1, xmm2, xmm3
 vcmpnltpd ymm1, ymm2, ymm3
 vcmpnltss xmm1, xmm2, xmm3
 vcmpnltsd xmm1, xmm2, xmm3
 vcmpnleps xmm1, xmm2, xmm3
 vcmpnlepd ymm1, ymm2, ymm3
 vcmpnless xmm1, xmm2, xmm3
 vcmpnlesd xmm1, xmm2, xmm3
 vcmpordps xmm1, xmm2, xmm3
 vcmpordpd ymm1, ymm2, ymm3
 vcmpordss xmm1, xmm2, xmm3
 vcmpordsd xmm1, xmm2, xmm3
 vcmpeq_uqps xmm1, xmm2, xmm3
 vcmpeq_uqpd ymm1, ymm2, ymm3
 vcmpeq_uqss xmm1, xmm2, xmm3
 vcmpeq_uqsd xmm1, xmm2, xmm3
 vcmpngeps xmm1, xmm2, xmm3
 vcmpngepd ymm1, ymm2, ymm3
 vcmpngess xmm1, xmm2, xmm3
 vcmpngesd xmm1, xmm2, xmm3
 vcmpngtps xmm1, xmm2, xmm3
 vcmpngtpd ymm1, ymm2, ymm3
 vcmpngtss xmm1, xmm2, xmm3
 vcmpngtsd xmm1, xmm2, xmm3
 vcmpfalseps xmm1, xmm2, xmm3
 vcmpfalsepd ymm1, ymm2, ymm3
 vcmpfalsess xmm1, xmm2, xmm3
 vcmpfalsesd xmm1, xmm2, xmm3
 vcmpneq_oqps xmm1, xmm2, xmm3
 vcmpneq_oqpd ymm1, ymm2, ymm3
 vcmpneq_oqss xmm1, xmm2, xmm3
 vcmpneq_oqsd xmm1, xmm2, xmm3
 vcmpgeps xmm1, xmm2, xmm3
 vcmpgepd ymm1, ymm2, ymm3
 vcmpgess xmm1, xmm2, xmm3
 vcmpgesd xmm1, xmm2, xmm3
 vcmpgtps xmm1, xmm2, xmm3
 vcmpgtpd ymm1, ymm2, ymm3
 vcmpgtss xmm1, xmm2, xmm3
 vcmpgtsd xmm1, xmm2, xmm3
 vcmptrueps xmm1, xmm2, xmm3
 vcmptruepd ymm1, ymm2, ymm3
 vcmptruess xmm1, xmm2, xmm3
 vcmptruesd xmm1, xmm2, xmm3
 vcmpeq_osps xmm1, xmm2, xmm3
 vcmpeq_ospd ymm1, ymm2, ymm3
 vcmpeq_osss xmm1, xmm2, xmm3
 vcmpeq_ossd xmm1, xmm2, xmm3
 vcmplt_oqps xmm1, xmm2, xmm3
 vcmplt_oqpd ymm1, ymm2, ymm3
 vcmplt_oqss xmm1, xmm2, xmm3
 vcmplt_oqsd xmm1, xmm2, xmm3
 vcmple_oqps xmm1, xmm2, xmm3
 vcmple_oqpd ymm1, ymm2, ymm3
 vcmple_oqss xmm1, xmm2, xmm3
 vcmple_oqsd xmm1, xmm2, xmm3
 vcmpunord_sps xmm1, xmm2, xmm3
 vcmpunord_spd ymm1, ymm2, ymm3
 vcmpunord_sss xmm1, xmm2, xmm3
 vcmpunord_ssd xmm1, xmm2, xmm3
 vcmpneq_usps xmm1, xmm2, xmm3
 vcmpneq_uspd ymm1, ymm2, ymm3
 vcmpneq_usss xmm1, xmm2, xmm3
 vcmpneq_ussd xmm1, xmm2, xmm3
 vcmpnlt_uqps xmm1, xmm2, xmm3
 vcmpnlt_uqpd ymm1, ymm2, ymm3
 vcmpnlt_uqss xmm1, xmm2, xmm3
 vcmpnlt_uqsd xmm1, xmm2, xmm3
 vcmpnle_uqps xmm1, xmm2, xmm3
 vcmpnle_uqpd ymm1, ymm2, ymm3
 vcmpnle_uqss xmm1, xmm2, xmm3
 vcmpnle_uqsd xmm1, xmm2, xmm3
 vcmpord_sps xmm1, xmm2, xmm3
 vcmpord_spd ymm1, ymm2, ymm3
 vcmpord_sss xmm1, xmm2, xmm3
 vcmpord_ssd xmm1, xmm2, xmm3
 vcmpeq_usps xmm1, xmm2, xmm3
 vcmpeq_uspd ymm1, ymm2, ymm3
 vcmpeq_usss xmm1, xmm2, xmm3
 vcmpeq_ussd xmm1, xmm2, xmm3
 vcmpnge_uqps xmm1, xmm2, xmm3
 vcmpnge_uqpd ymm1, ymm2, ymm3
 vcmpnge_uqss xmm1, xmm2, xmm3
 vcmpnge_uqsd xmm1, xmm2, xmm3
 vcmpngt_uqps xmm1, xmm2, xmm3
 vcmpngt_uqpd ymm1, ymm2, ymm3
 vcmpngt_uqss xmm1, xmm2, xmm3
 vcmpngt_uqsd xmm1, xmm2, xmm3
 vcmpfalse_osps xmm1, xmm2, xmm3
 vcmpfalse_ospd ymm1, ymm2, ymm3
 vcmpfalse_osss xmm1, xmm2, xmm3
 vcmpfalse_ossd xmm1, xmm2, xmm3
 vcmpneq_osps xmm1, xmm2, xmm3
 vcmpneq_ospd ymm1, ymm2, ymm3
 vcmpneq_osss xmm1, xmm2, xmm3
 vcmpneq_ossd xmm1, xmm2, xmm3
 vcmpge_oqps xmm1, xmm2, xmm3
 vcmpge_oqpd ymm1, ymm2, ymm3
 vcmpge_oqss xmm1, xmm2, xmm3
 vcmpge_oqsd xmm1, xmm2, xmm3
 vcmpgt_oqps xmm1, xmm2, xmm3
 vcmpgt_oqpd ymm1, ymm2, ymm3
 vcmpgt_oqss xmm1, xmm2, xmm3
 vcmpgt_oqsd xmm1, xmm2, xmm3
 vcmptrue_usps xmm1, xmm2, xmm3
 vcmptrue_uspd ymm1, ymm2, ymm3
 vcmptrue_usss xmm1, xmm2, xmm3
 vcmptrue_ussd xmm1, xmm2, xmm3
 vcmpeqps xmm1, xmm2, dword ptr [rbx]
 vcmpeqpd ymm1, ymm2, qword ptr [rbx]
 vcmpeqps k1, zmm1, dword ptr [rbx]
 vcmpltps k1, zmm1, dword bcst [rbx]
 vcmpps k1, zmm1, dword ptr [rbx], 1
 vcmpeqps k1 {k2}, zmm1, zmm2
 vcmpeqss xmm1, xmm2, dword ptr [rbx]
end

; CHECK:      Contents of section .text$mn:
; CHECK-NEXT: 0000 0fc2ca00 660fc2ca 00f30fc2 ca00f20f
; CHECK-NEXT: 0010 c2ca000f c2ca0166 0fc2ca01 f30fc2ca
; CHECK-NEXT: 0020 01f20fc2 ca010fc2 ca02660f c2ca02f3
; CHECK-NEXT: 0030 0fc2ca02 f20fc2ca 020fc2ca 03660fc2
; CHECK-NEXT: 0040 ca03f30f c2ca03f2 0fc2ca03 0fc2ca04
; CHECK-NEXT: 0050 660fc2ca 04f30fc2 ca04f20f c2ca040f
; CHECK-NEXT: 0060 c2ca0566 0fc2ca05 f30fc2ca 05f20fc2
; CHECK-NEXT: 0070 ca050fc2 ca06660f c2ca06f3 0fc2ca06
; CHECK-NEXT: 0080 f20fc2ca 060fc2ca 07660fc2 ca07f30f
; CHECK-NEXT: 0090 c2ca07f2 0fc2ca07 0fc20300 0fc20301
; CHECK-NEXT: 00a0 660fc203 00f30fc2 0300f20f c20300c5
; CHECK-NEXT: 00b0 e8c2cb00 c5edc2cb 00c5eac2 cb00c5eb
; CHECK-NEXT: 00c0 c2cb00c5 e8c2cb01 c5edc2cb 01c5eac2
; CHECK-NEXT: 00d0 cb01c5eb c2cb01c5 e8c2cb02 c5edc2cb
; CHECK-NEXT: 00e0 02c5eac2 cb02c5eb c2cb02c5 e8c2cb03
; CHECK-NEXT: 00f0 c5edc2cb 03c5eac2 cb03c5eb c2cb03c5
; CHECK-NEXT: 0100 e8c2cb04 c5edc2cb 04c5eac2 cb04c5eb
; CHECK-NEXT: 0110 c2cb04c5 e8c2cb05 c5edc2cb 05c5eac2
; CHECK-NEXT: 0120 cb05c5eb c2cb05c5 e8c2cb06 c5edc2cb
; CHECK-NEXT: 0130 06c5eac2 cb06c5eb c2cb06c5 e8c2cb07
; CHECK-NEXT: 0140 c5edc2cb 07c5eac2 cb07c5eb c2cb07c5
; CHECK-NEXT: 0150 e8c2cb08 c5edc2cb 08c5eac2 cb08c5eb
; CHECK-NEXT: 0160 c2cb08c5 e8c2cb09 c5edc2cb 09c5eac2
; CHECK-NEXT: 0170 cb09c5eb c2cb09c5 e8c2cb0a c5edc2cb
; CHECK-NEXT: 0180 0ac5eac2 cb0ac5eb c2cb0ac5 e8c2cb0b
; CHECK-NEXT: 0190 c5edc2cb 0bc5eac2 cb0bc5eb c2cb0bc5
; CHECK-NEXT: 01a0 e8c2cb0c c5edc2cb 0cc5eac2 cb0cc5eb
; CHECK-NEXT: 01b0 c2cb0cc5 e8c2cb0d c5edc2cb 0dc5eac2
; CHECK-NEXT: 01c0 cb0dc5eb c2cb0dc5 e8c2cb0e c5edc2cb
; CHECK-NEXT: 01d0 0ec5eac2 cb0ec5eb c2cb0ec5 e8c2cb0f
; CHECK-NEXT: 01e0 c5edc2cb 0fc5eac2 cb0fc5eb c2cb0fc5
; CHECK-NEXT: 01f0 e8c2cb10 c5edc2cb 10c5eac2 cb10c5eb
; CHECK-NEXT: 0200 c2cb10c5 e8c2cb11 c5edc2cb 11c5eac2
; CHECK-NEXT: 0210 cb11c5eb c2cb11c5 e8c2cb12 c5edc2cb
; CHECK-NEXT: 0220 12c5eac2 cb12c5eb c2cb12c5 e8c2cb13
; CHECK-NEXT: 0230 c5edc2cb 13c5eac2 cb13c5eb c2cb13c5
; CHECK-NEXT: 0240 e8c2cb14 c5edc2cb 14c5eac2 cb14c5eb
; CHECK-NEXT: 0250 c2cb14c5 e8c2cb15 c5edc2cb 15c5eac2
; CHECK-NEXT: 0260 cb15c5eb c2cb15c5 e8c2cb16 c5edc2cb
; CHECK-NEXT: 0270 16c5eac2 cb16c5eb c2cb16c5 e8c2cb17
; CHECK-NEXT: 0280 c5edc2cb 17c5eac2 cb17c5eb c2cb17c5
; CHECK-NEXT: 0290 e8c2cb18 c5edc2cb 18c5eac2 cb18c5eb
; CHECK-NEXT: 02a0 c2cb18c5 e8c2cb19 c5edc2cb 19c5eac2
; CHECK-NEXT: 02b0 cb19c5eb c2cb19c5 e8c2cb1a c5edc2cb
; CHECK-NEXT: 02c0 1ac5eac2 cb1ac5eb c2cb1ac5 e8c2cb1b
; CHECK-NEXT: 02d0 c5edc2cb 1bc5eac2 cb1bc5eb c2cb1bc5
; CHECK-NEXT: 02e0 e8c2cb1c c5edc2cb 1cc5eac2 cb1cc5eb
; CHECK-NEXT: 02f0 c2cb1cc5 e8c2cb1d c5edc2cb 1dc5eac2
; CHECK-NEXT: 0300 cb1dc5eb c2cb1dc5 e8c2cb1e c5edc2cb
; CHECK-NEXT: 0310 1ec5eac2 cb1ec5eb c2cb1ec5 e8c2cb1f
; CHECK-NEXT: 0320 c5edc2cb 1fc5eac2 cb1fc5eb c2cb1fc5
; CHECK-NEXT: 0330 e8c20b00 c5edc20b 0062f174 48c20b00
; CHECK-NEXT: 0340 62f17458 c20b0162 f17448c2 0b0162f1
; CHECK-NEXT: 0350 744ac2ca 00c5eac2 0b00
