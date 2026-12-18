# REQUIRES: x86
# link.exe 14.51 /dynamicdeopt (observed): the .alt image has its sections and
# its variables at the RVAs of the optimized image. Here main has 5000 bytes
# of code and 64 bytes before gi; its twin 2 and 8. The .alt link moves .rdata
# up to its RVA in a.exe (growing .text over the gap) and gi's chunk so that gi
# keeps its RVA (read from a.pdb's /UniqueID through the twin's .pmd_uniqueid).

# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.alt.s -o a.alt.obj
# RUN: lld-link /entry:main /subsystem:console /debug /dynamicdeopt a.obj /out:a.exe
# RUN: llvm-readobj --sections a.exe a.alt.exe | FileCheck --check-prefix=LAY %s
# RUN: llvm-pdbutil dump -publics a.pdb | FileCheck --check-prefix=PUB %s
# RUN: llvm-pdbutil dump -publics a.alt.pdb | FileCheck --check-prefix=PUB %s

# LAY:      File: a.exe
# LAY:      Name: .rdata
# LAY-NEXT:   VirtualSize:
# LAY-NEXT:   VirtualAddress: [[RDATA:0x[0-9A-F]+]]
# LAY:      Name: .data
# LAY-NEXT:   VirtualSize:
# LAY-NEXT:   VirtualAddress: [[DATA:0x[0-9A-F]+]]
# LAY:      File: a.alt.exe
# LAY:      Name: .text
# LAY-NEXT:   VirtualSize: 0x2000
# LAY-NEXT:   VirtualAddress: 0x1000
# LAY:      Name: .rdata
# LAY-NEXT:   VirtualSize:
# LAY-NEXT:   VirtualAddress: [[RDATA]]
# LAY:      Name: .data
# LAY-NEXT:   VirtualSize:
# LAY-NEXT:   VirtualAddress: [[DATA]]

# PUB:      `gi`
# PUB-NEXT:   flags = none, addr = {{[0-9]+}}:0064

#--- a.s
  .text
  .globl main
main:
  .fill 5000, 1, 0x90
  retq

  .data
  .zero 64
  .globl gi
gi:
  .long 1

  .section .pmd_uniqueid,"dr"
  .ascii "AAAAAAAAAAAAAAAA"
  .rva main
  .ascii "BBBBBBBBBBBBBBBB"
  .rva gi

  .section .pmd_optdep,"dr"
  .ascii "AAAAAAAAAAAAAAAA"
  .long 1
  .byte 5
  .ascii "AAAAAAAAAAAAAAAA"

#--- a.alt.s
  .text
  .globl main
main:
  nop
  retq

  .data
  .zero 8
  .globl gi
gi:
  .long 1

  .section .pmd_uniqueid,"dr"
  .ascii "AAAAAAAAAAAAAAAA"
  .rva main
  .ascii "BBBBBBBBBBBBBBBB"
  .rva gi
