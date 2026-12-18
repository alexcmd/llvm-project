# REQUIRES: x86
# link.exe 14.51 /dynamicdeopt (observed): the link also links the .alt twins
# into a.alt.exe/a.alt.pdb (by running the linker again with
# /dynamicdeopt-deoptlink /fixed:no), names a.alt.exe in debug directory entry
# 21 of a.exe {u32 stamp, u32 size, UTF-16 name}, and moves the .pmd_* sections
# into named PDB streams (the image keeps .pmd_uniqueid zeroed; .pmd_optdep is
# not in the image). The .alt PDB also gets <DynamicDeoptimizeData>: header
# (16), one record {alt RVA, 1, 0, 1, main RVA, {site, target, 0}} (32), two
# pairs each way (32), GUID and age of a.pdb (20).

# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.alt.s -o a.alt.obj
# RUN: lld-link /entry:main /subsystem:console /debug /dynamicdeopt a.obj /out:a.exe
# RUN: llvm-readobj --coff-debug-directory a.exe | FileCheck --check-prefix=DIR %s
# RUN: llvm-readobj --sections --section-data a.exe | FileCheck --check-prefix=SEC %s
# RUN: llvm-pdbutil dump -streams a.pdb | FileCheck --check-prefix=MAIN %s
# RUN: llvm-pdbutil export -stream=/UniqueID -out=- a.pdb | FileCheck --check-prefix=UID %s
# RUN: llvm-pdbutil export -stream=/OptDep -out=- a.pdb | FileCheck --check-prefix=OPT %s
# RUN: llvm-readobj --coff-debug-directory a.alt.exe | FileCheck --check-prefix=ALTDIR %s
# RUN: llvm-pdbutil dump -streams a.alt.pdb | FileCheck --check-prefix=ALT %s
# RUN: llvm-pdbutil export -stream=/UniqueIDRef -out=- a.alt.pdb | FileCheck --check-prefix=REF %s

# Without /dynamicdeopt nothing of this.
# RUN: lld-link /entry:main /subsystem:console /debug a.obj /out:b.exe
# RUN: llvm-readobj --coff-debug-directory b.exe | FileCheck --check-prefix=NODIR %s
# RUN: not ls b.alt.exe

# DIR:      Type: {{.*}}0x15
# DIR:      RawData (
# DIR-NEXT:   0000: {{[0-9A-F]+}} {{[0-9A-F]+}} 61002E00 61006C00
# DIR-NEXT:   0010: 74002E00 65007800 65000000

# SEC:      Name: .pmd_uni
# SEC:      SectionData (
# SEC-NEXT:   0000: 00000000 00000000 00000000 00000000
# SEC-NEXT:   0010: 00000000 00000000 00000000 00000000
# SEC-NEXT:   0020: 00000000 00000000

# MAIN-DAG: (    48 bytes): [Named Stream "/UniqueID"]
# MAIN-DAG: (    45 bytes): [Named Stream "/OptDep"]

# UID: STIU{{.*}}AAAAAAAAAAAAAAAA{{.*}}BBBBBBBBBBBBBBBB
# OPT: STPO{{.*}}AAAAAAAAAAAAAAAA{{.*}}AAAAAAAAAAAAAAAA

# ALTDIR-NOT: Type: {{.*}}0x15
# ALT-DAG: (    48 bytes): [Named Stream "/UniqueID"]
# ALT-DAG: (    56 bytes): [Named Stream "/UniqueIDRef"]
# ALT-DAG: (   100 bytes): [Named Stream "<DynamicDeoptimizeData>"]
# ALT-NOT: /OptDep

# REF: UXIF{{.*}}AAAAAAAAAAAAAAAA{{.*}}BBBBBBBBBBBBBBBB

# NODIR-NOT: Type: {{.*}}0x15

#--- a.s
  .text
  .globl main
main:
  retq

  .data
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
  .globl gi
gi:
  .long 1

  .section .pmd_uniqueid,"dr"
  .ascii "AAAAAAAAAAAAAAAA"
  .rva main
  .ascii "BBBBBBBBBBBBBBBB"
  .rva gi

  .section .pmd_uniqueidref,"dr"
  .ascii "AAAAAAAAAAAAAAAA"
  .long 1
  .quad main+1
  .long 1
  .ascii "BBBBBBBBBBBBBBBB"
