# REQUIRES: x86
# A string literal of an object built with /fsanitize=address is registered in a .ASAN$GL entry (clang-cl 23.1.8, llvm-readobj -x -r: 64 bytes, the literal's address, its size, its size with the redzone) and its section carries the redzone after the literal: ASan poisons it at run time.
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -defsym REDZONE=1 -o %t.obj %s
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -defsym REDZONE=0 -o %t-plain.obj %s

# The default link (REF and ICF on, no /DEBUG) has string tail merging on: the empty literal, 32 zero bytes, is the tail of the longer one.
# RUN: lld-link %t.obj /out:%t.exe /entry:main /subsystem:console
# RUN: llvm-objdump -s %t.exe | FileCheck --check-prefix=KEPT %s
# RUN: lld-link %t.obj /out:%t.exe /entry:main /subsystem:console /opt:lldtailmerge /opt:noicf
# RUN: llvm-objdump -s %t.exe | FileCheck --check-prefix=KEPT %s
# RUN: lld-link %t.obj /out:%t.exe /entry:main /subsystem:console /opt:nolldtailmerge
# RUN: llvm-objdump -s %t.exe | FileCheck --check-prefix=KEPT %s

# Without the redzone the same two literals are tail merged: the empty one is the terminator of the longer one.
# RUN: lld-link %t-plain.obj /out:%t-plain.exe /entry:main /subsystem:console
# RUN: llvm-objdump -s %t-plain.exe | FileCheck --check-prefix=PLAIN %s

.globl main
main:
  .8byte "??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@"
  .8byte "??_C@_00CNPNBAHC@?$AA@"
  ret

.section .rdata,"dr",discard,"??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@"
.globl "??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@"
"??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@":
.if REDZONE
.p2align 5
.endif
.asciz "0123456789abcdefg"
.if REDZONE
.zero 46
.section .ASAN$GL,"drw",associative,"??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@"
.8byte "??_C@_0BC@NNEMOPII@0123456789abcdefg?$AA@"
.8byte 18
.8byte 64
.zero 40
.endif

.section .rdata,"dr",discard,"??_C@_00CNPNBAHC@?$AA@"
.globl "??_C@_00CNPNBAHC@?$AA@"
"??_C@_00CNPNBAHC@?$AA@":
.if REDZONE
.p2align 5
.zero 32
.section .ASAN$GL,"drw",associative,"??_C@_00CNPNBAHC@?$AA@"
.8byte "??_C@_00CNPNBAHC@?$AA@"
.8byte 1
.8byte 32
.zero 40
.else
.zero 1
.endif

# KEPT:      Contents of section .text:
# KEPT-NEXT:  140001000 00200040 01000000 40200040 01000000
# PLAIN:     Contents of section .text:
# PLAIN-NEXT: 140001000 00200040 01000000 11200040 01000000
