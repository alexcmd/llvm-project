# REQUIRES: x86
# The export file (.exp) as link.exe 14.51.36260 writes it (measured on its
# output: the .edata bytes, relocations and symbol table below are link.exe's
# for the same exports and image names), and when it is written. The
# .debug$S carries lld-link's own identity and paths.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc ex.s -o ex.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc ex32.s -o ex32.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc undef.s -o undef.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc plain.s -o plain.obj

## Explicit ordinals with gaps: the base is the lowest explicit ordinal, the
## other exports take the lowest free ordinals in name order.
# RUN: lld-link -dll -noentry ex.obj -out:e21.dll -export:g1,@5 -export:g2,@2 \
# RUN:   -export:a1=g2 -export:a2=g2 -export:a3=g2 -export:a4=g2 \
# RUN:   | FileCheck --check-prefix=E21-MSG %s
# E21-MSG: {{^}}   Creating library e21.lib and object e21.exp{{$}}
# RUN: llvm-objdump -p e21.dll | FileCheck --check-prefix=E21-DLL %s
# E21-DLL:      Ordinal base: 2
# E21-DLL:      {{^ +2 +0x[0-9a-f]+ +g2$}}
# E21-DLL-NEXT: {{^ +3 +0x[0-9a-f]+ +a1$}}
# E21-DLL-NEXT: {{^ +4 +0x[0-9a-f]+ +a2$}}
# E21-DLL-NEXT: {{^ +5 +0x[0-9a-f]+ +g1$}}
# E21-DLL-NEXT: {{^ +6 +0x[0-9a-f]+ +a3$}}
# E21-DLL-NEXT: {{^ +7 +0x[0-9a-f]+ +a4$}}
# E21-DLL-NEXT: {{^ +8 +0x[0-9a-f]+ +dv$}}
## The export directory's TimeDateStamp is FFFFFFFF, in the image too (the
## export data kept in a section of its own to look at it).
# RUN: lld-link -dll -noentry ex.obj -out:e21m.dll -export:g1 -merge:.edata=.expdir > /dev/null
# RUN: llvm-objdump -s -j .expdir e21m.dll | FileCheck --check-prefix=E21-TS %s
# E21-TS:      Contents of section .expdir:
# E21-TS-NEXT: {{^ [0-9a-f]+ 00000000 ffffffff 00000000 }}
# RUN: llvm-readobj --file-headers e21.exp | FileCheck --check-prefix=E21-HDR %s
# E21-HDR: Machine: IMAGE_FILE_MACHINE_AMD64 (0x8664)
# E21-HDR: SectionCount: 2
# E21-HDR: TimeDateStamp: {{.*}}(0xFFFFFFFF)
# RUN: llvm-readobj --sections e21.exp | FileCheck --check-prefix=E21-SEC %s
# RUN: llvm-objdump -s -j .edata e21.exp | FileCheck --check-prefix=E21-DATA %s
# RUN: llvm-objdump -r e21.exp | FileCheck --check-prefix=E21-REL %s
# RUN: llvm-objdump -t e21.exp | FileCheck --check-prefix=E21-SYM %s
# RUN: llvm-readobj --codeview e21.exp | FileCheck --check-prefix=E21-CV %s
# E21-HDR: SymbolCount: 22
# E21-SEC: Name: .edata
# E21-SEC: RawDataSize: 139
# E21-SEC: PointerToRawData: 0x64
# E21-SEC: PointerToRelocations: 0xF0
# E21-SEC: RelocationCount: 18
# E21-SEC: Characteristics [ (0x40000040)
# E21-SEC: Name: .debug$S
# E21-SEC: PointerToRawData: 0x1A4
# E21-SEC: RelocationCount: 0
# E21-SEC: Characteristics [ (0x42100040)
# E21-DATA: Contents of section .edata:
# E21-DATA-NEXT: {{^}} 0000 00000000 ffffffff 00000000 00000000
# E21-DATA-NEXT: {{^}} 0010 02000000 07000000 07000000 00000000
# E21-DATA-NEXT: {{^}} 0020 00000000 00000000 00000000 00000000
# E21-DATA-NEXT: {{^}} 0030 00000000 00000000 00000000 00000000
# E21-DATA-NEXT: {{^}} 0040 00000000 00000000 00000000 00000000
# E21-DATA-NEXT: {{^}} 0050 00000000 00000000 00000000 00000000
# E21-DATA-NEXT: {{^}} 0060 01000200 04000500 06000300 00006532
# E21-DATA-NEXT: {{^}} 0070 312e646c 6c006131 00613200 61330061
# E21-DATA-NEXT: {{^}} 0080 34006476 00673100 673200
# E21-REL: RELOCATION RECORDS FOR [.edata]:
# E21-REL-NEXT: OFFSET
# E21-REL-NEXT: {{^0*}}c IMAGE_REL_AMD64_ADDR32NB {{ *}}szName{{$}}
# E21-REL-NEXT: {{^0*}}1c IMAGE_REL_AMD64_ADDR32NB {{ *}}rgpv{{$}}
# E21-REL-NEXT: {{^0*}}20 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgszName{{$}}
# E21-REL-NEXT: {{^0*}}24 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgwOrd{{$}}
# E21-REL-NEXT: {{^0*}}2c IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E21-REL-NEXT: {{^0*}}44 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00003{{$}}
# E21-REL-NEXT: {{^0*}}30 IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E21-REL-NEXT: {{^0*}}48 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00004{{$}}
# E21-REL-NEXT: {{^0*}}38 IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E21-REL-NEXT: {{^0*}}4c IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00006{{$}}
# E21-REL-NEXT: {{^0*}}3c IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E21-REL-NEXT: {{^0*}}50 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00007{{$}}
# E21-REL-NEXT: {{^0*}}40 IMAGE_REL_AMD64_ADDR32NB {{ *}}dv{{$}}
# E21-REL-NEXT: {{^0*}}54 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00008{{$}}
# E21-REL-NEXT: {{^0*}}34 IMAGE_REL_AMD64_ADDR32NB {{ *}}g1{{$}}
# E21-REL-NEXT: {{^0*}}58 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00005{{$}}
# E21-REL-NEXT: {{^0*}}28 IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E21-REL-NEXT: {{^0*}}5c IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00002{{$}}
# E21-SYM: SYMBOL TABLE:
# E21-SYM-NEXT: [ 0](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x01008da4 @comp.id
# E21-SYM-NEXT: [ 1](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000810 @feat.00
# E21-SYM-NEXT: [ 2](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .edata
# E21-SYM-NEXT: [ 3](sec  2)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .debug$S
# E21-SYM-NEXT: [ 4](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000006e szName
# E21-SYM-NEXT: [ 5](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000028 rgpv
# E21-SYM-NEXT: [ 6](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000044 rgszName
# E21-SYM-NEXT: [ 7](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000060 rgwOrd
# E21-SYM-NEXT: [ 8](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000076 $N00003
# E21-SYM-NEXT: [ 9](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000079 $N00004
# E21-SYM-NEXT: [10](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000007c $N00006
# E21-SYM-NEXT: [11](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000007f $N00007
# E21-SYM-NEXT: [12](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000082 $N00008
# E21-SYM-NEXT: [13](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000085 $N00005
# E21-SYM-NEXT: [14](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000088 $N00002
# E21-SYM-NEXT: [15](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E21-SYM-NEXT: [16](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E21-SYM-NEXT: [17](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E21-SYM-NEXT: [18](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E21-SYM-NEXT: [19](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 dv
# E21-SYM-NEXT: [20](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g1
# E21-SYM-NEXT: [21](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E21-CV:      Magic: 0x4
# E21-CV:      SubSectionType: Symbols (0xF1)
# E21-CV:      Kind: S_OBJNAME (0x1101)
# E21-CV-NEXT: Signature: 0x0
# E21-CV-NEXT: ObjectName: e21.exp
# E21-CV:      Kind: S_COMPILE3 (0x113C)
# E21-CV:      Machine: X64 (0xD0)
# E21-CV:      BackendVersion: 14.51.36260.0
# E21-CV-NEXT: VersionName: lld-link openrt
# E21-CV:      Kind: S_ENVBLOCK (0x113D)
# E21-CV-NEXT: Entries [
# E21-CV-NEXT:   cwd
# E21-CV-NEXT:   {{.+}}
# E21-CV-NEXT:   exe
# E21-CV-NEXT:   {{.+}}
# E21-CV-NEXT: ]
# E21-CV:      Ordinal: 3
# E21-CV-NEXT: Flags [ (0x0)
# E21-CV-NEXT: ]
# E21-CV-NEXT: Name: g2
# E21-CV:      Ordinal: 4
# E21-CV:      Name: g2
# E21-CV:      Ordinal: 6
# E21-CV:      Name: g2
# E21-CV:      Ordinal: 7
# E21-CV:      Name: g2
# E21-CV:      Ordinal: 8
# E21-CV-NEXT: Flags [ (0x2)
# E21-CV-NEXT:   IsData (0x2)
# E21-CV-NEXT: ]
# E21-CV-NEXT: Name: dv
# E21-CV:      Ordinal: 5
# E21-CV-NEXT: Flags [ (0x10)
# E21-CV-NEXT:   HasExplicitOrdinal (0x10)
# E21-CV-NEXT: ]
# E21-CV-NEXT: Name: g1
# E21-CV:      Ordinal: 2
# E21-CV-NEXT: Flags [ (0x10)
# E21-CV:      Name: g2
# E21-CV-NOT:  Ordinal:
# E21-CV-NOT:  FileChecksums

## /DEF: NONAME, DATA, PRIVATE, an alias; a file checksum of the .def follows.
# RUN: lld-link -dll -noentry ex.obj -out:e15.dll -def:f.def \
# RUN:   | FileCheck --check-prefix=E15-MSG %s
# E15-MSG: {{^}}   Creating library e15.lib and object e15.exp{{$}}
# RUN: llvm-readobj --sections e15.exp | FileCheck --check-prefix=E15-SEC %s
# RUN: llvm-objdump -s -j .edata e15.exp | FileCheck --check-prefix=E15-DATA %s
# RUN: llvm-objdump -r e15.exp | FileCheck --check-prefix=E15-REL %s
# RUN: llvm-objdump -t e15.exp | FileCheck --check-prefix=E15-SYM %s
# RUN: llvm-readobj --codeview e15.exp | FileCheck --check-prefix=E15-CV %s
# E15-CV:      Ordinal: 4
# E15-CV-NEXT: Flags [ (0x2)
# E15-CV:      Name: dv
# E15-CV:      Ordinal: 3
# E15-CV-NEXT: Flags [ (0x18)
# E15-CV-NEXT:   HasExplicitOrdinal (0x10)
# E15-CV-NEXT:   HasNoName (0x8)
# E15-CV-NEXT: ]
# E15-CV-NEXT: Name: g1
# E15-CV:      Ordinal: 6
# E15-CV-NEXT: Flags [ (0x4)
# E15-CV-NEXT:   IsPrivate (0x4)
# E15-CV-NEXT: ]
# E15-CV-NEXT: Name: g2
# E15-CV:      Ordinal: 5
# E15-CV-NEXT: Flags [ (0x10)
# E15-CV:      Name: g2
# E15-CV:      SubSectionType: FileChecksums (0xF4)
# E15-CV:      Filename: {{.*}}f.def
# E15-CV-NEXT: ChecksumSize: 0x20
# E15-CV-NEXT: ChecksumKind: SHA256 (0x3)
# E15-SEC: Name: .edata
# E15-SEC: RawDataSize: 91
# E15-SEC: PointerToRawData: 0x64
# E15-SEC: PointerToRelocations: 0xC0
# E15-SEC: RelocationCount: 11
# E15-SEC: Characteristics [ (0x40000040)
# E15-SEC: Name: .debug$S
# E15-SEC: PointerToRawData: 0x12E
# E15-SEC: RelocationCount: 0
# E15-SEC: Characteristics [ (0x42100040)
# E15-DATA: Contents of section .edata:
# E15-DATA-NEXT: {{^}} 0000 00000000 ffffffff 00000000 00000000
# E15-DATA-NEXT: {{^}} 0010 03000000 04000000 03000000 00000000
# E15-DATA-NEXT: {{^}} 0020 00000000 00000000 00000000 00000000
# E15-DATA-NEXT: {{^}} 0030 00000000 00000000 00000000 00000000
# E15-DATA-NEXT: {{^}} 0040 00000000 01000300 02006531 352e646c
# E15-DATA-NEXT: {{^}} 0050 6c006476 00673200 673300
# E15-REL: RELOCATION RECORDS FOR [.edata]:
# E15-REL-NEXT: OFFSET
# E15-REL-NEXT: {{^0*}}c IMAGE_REL_AMD64_ADDR32NB {{ *}}szName{{$}}
# E15-REL-NEXT: {{^0*}}1c IMAGE_REL_AMD64_ADDR32NB {{ *}}rgpv{{$}}
# E15-REL-NEXT: {{^0*}}20 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgszName{{$}}
# E15-REL-NEXT: {{^0*}}24 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgwOrd{{$}}
# E15-REL-NEXT: {{^0*}}2c IMAGE_REL_AMD64_ADDR32NB {{ *}}dv{{$}}
# E15-REL-NEXT: {{^0*}}38 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00004{{$}}
# E15-REL-NEXT: {{^0*}}28 IMAGE_REL_AMD64_ADDR32NB {{ *}}g1{{$}}
# E15-REL-NEXT: {{^0*}}34 IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E15-REL-NEXT: {{^0*}}3c IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00006{{$}}
# E15-REL-NEXT: {{^0*}}30 IMAGE_REL_AMD64_ADDR32NB {{ *}}g2{{$}}
# E15-REL-NEXT: {{^0*}}40 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00005{{$}}
# E15-SYM: SYMBOL TABLE:
# E15-SYM-NEXT: [ 0](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x01008da4 @comp.id
# E15-SYM-NEXT: [ 1](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000810 @feat.00
# E15-SYM-NEXT: [ 2](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .edata
# E15-SYM-NEXT: [ 3](sec  2)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .debug$S
# E15-SYM-NEXT: [ 4](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000004a szName
# E15-SYM-NEXT: [ 5](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000028 rgpv
# E15-SYM-NEXT: [ 6](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000038 rgszName
# E15-SYM-NEXT: [ 7](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000044 rgwOrd
# E15-SYM-NEXT: [ 8](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000052 $N00004
# E15-SYM-NEXT: [ 9](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000055 $N00006
# E15-SYM-NEXT: [10](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000058 $N00005
# E15-SYM-NEXT: [11](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 dv
# E15-SYM-NEXT: [12](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g1
# E15-SYM-NEXT: [13](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2
# E15-SYM-NEXT: [14](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g2

## x86: decorated internal names, 32BIT_MACHINE, DIR32NB.
# RUN: lld-link -dll -noentry -safeseh:no ex32.obj -out:e16.dll \
# RUN:   | FileCheck --check-prefix=E16-MSG %s
# E16-MSG: {{^}}   Creating library e16.lib and object e16.exp{{$}}
# RUN: llvm-readobj --file-headers e16.exp | FileCheck --check-prefix=E16-HDR %s
# E16-HDR: Machine: IMAGE_FILE_MACHINE_I386 (0x14C)
# E16-HDR: Characteristics [ (0x100)
# E16-HDR-NEXT: IMAGE_FILE_32BIT_MACHINE (0x100)
# RUN: llvm-readobj --sections e16.exp | FileCheck --check-prefix=E16-SEC %s
# RUN: llvm-objdump -s -j .edata e16.exp | FileCheck --check-prefix=E16-DATA %s
# RUN: llvm-objdump -r e16.exp | FileCheck --check-prefix=E16-REL %s
# RUN: llvm-objdump -t e16.exp | FileCheck --check-prefix=E16-SYM %s
# RUN: llvm-readobj --codeview e16.exp | FileCheck --check-prefix=E16-CV %s
# E16-CV: Machine: Intel80386 (0x3)
# E16-CV: Ordinal: 1
# E16-CV: Name: _dv
# E16-CV: Ordinal: 2
# E16-CV: Name: _g1
# E16-SEC: Name: .edata
# E16-SEC: RawDataSize: 74
# E16-SEC: PointerToRawData: 0x64
# E16-SEC: PointerToRelocations: 0xAE
# E16-SEC: RelocationCount: 8
# E16-SEC: Characteristics [ (0x40000040)
# E16-SEC: Name: .debug$S
# E16-SEC: PointerToRawData: 0xFE
# E16-SEC: RelocationCount: 0
# E16-SEC: Characteristics [ (0x42100040)
# E16-DATA: Contents of section .edata:
# E16-DATA-NEXT: {{^}} 0000 00000000 ffffffff 00000000 00000000
# E16-DATA-NEXT: {{^}} 0010 01000000 02000000 02000000 00000000
# E16-DATA-NEXT: {{^}} 0020 00000000 00000000 00000000 00000000
# E16-DATA-NEXT: {{^}} 0030 00000000 00000000 00000100 6531362e
# E16-DATA-NEXT: {{^}} 0040 646c6c00 64760067 3100
# E16-REL: RELOCATION RECORDS FOR [.edata]:
# E16-REL-NEXT: OFFSET
# E16-REL-NEXT: {{^0*}}c IMAGE_REL_I386_DIR32NB {{ *}}szName{{$}}
# E16-REL-NEXT: {{^0*}}1c IMAGE_REL_I386_DIR32NB {{ *}}rgpv{{$}}
# E16-REL-NEXT: {{^0*}}20 IMAGE_REL_I386_DIR32NB {{ *}}rgszName{{$}}
# E16-REL-NEXT: {{^0*}}24 IMAGE_REL_I386_DIR32NB {{ *}}rgwOrd{{$}}
# E16-REL-NEXT: {{^0*}}28 IMAGE_REL_I386_DIR32NB {{ *}}_dv{{$}}
# E16-REL-NEXT: {{^0*}}30 IMAGE_REL_I386_DIR32NB {{ *}}$N00001{{$}}
# E16-REL-NEXT: {{^0*}}2c IMAGE_REL_I386_DIR32NB {{ *}}_g1{{$}}
# E16-REL-NEXT: {{^0*}}34 IMAGE_REL_I386_DIR32NB {{ *}}$N00002{{$}}
# E16-SYM: SYMBOL TABLE:
# E16-SYM-NEXT: [ 0](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x01008da4 @comp.id
# E16-SYM-NEXT: [ 1](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000810 @feat.00
# E16-SYM-NEXT: [ 2](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .edata
# E16-SYM-NEXT: [ 3](sec  2)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .debug$S
# E16-SYM-NEXT: [ 4](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000003c szName
# E16-SYM-NEXT: [ 5](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000028 rgpv
# E16-SYM-NEXT: [ 6](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000030 rgszName
# E16-SYM-NEXT: [ 7](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000038 rgwOrd
# E16-SYM-NEXT: [ 8](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000044 $N00001
# E16-SYM-NEXT: [ 9](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000047 $N00002
# E16-SYM-NEXT: [10](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 _dv
# E16-SYM-NEXT: [11](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 _g1

## A forwarder: its target string follows its name; its slot is relocated to
## a static named after the export.
# RUN: lld-link -dll -noentry ex.obj -out:e20.dll -export:fw=kernel32.Sleep -implib:x20.lib \
# RUN:   | FileCheck --check-prefix=E20-MSG %s
# E20-MSG: {{^}}   Creating library x20.lib and object x20.exp{{$}}
# RUN: llvm-objdump -s -j .edata x20.exp | FileCheck --check-prefix=E20-DATA %s
# RUN: llvm-objdump -r x20.exp | FileCheck --check-prefix=E20-REL %s
# RUN: llvm-objdump -t x20.exp | FileCheck --check-prefix=E20-SYM %s
# RUN: llvm-readobj --codeview x20.exp | FileCheck --check-prefix=E20-CV %s
# E20-CV:      Ordinal: 2
# E20-CV-NEXT: Flags [ (0x20)
# E20-CV-NEXT:   IsForwarder (0x20)
# E20-CV-NEXT: ]
# E20-CV-NEXT: Name: fw
# E20-DATA: Contents of section .edata:
# E20-DATA-NEXT: {{^}} 0000 00000000 ffffffff 00000000 00000000
# E20-DATA-NEXT: {{^}} 0010 01000000 03000000 03000000 00000000
# E20-DATA-NEXT: {{^}} 0020 00000000 00000000 00000000 00000000
# E20-DATA-NEXT: {{^}} 0030 00000000 00000000 00000000 00000000
# E20-DATA-NEXT: {{^}} 0040 00000100 02006532 302e646c 6c006476
# E20-DATA-NEXT: {{^}} 0050 00667700 6b65726e 656c3332 2e536c65
# E20-DATA-NEXT: {{^}} 0060 65700067 3100
# E20-REL: RELOCATION RECORDS FOR [.edata]:
# E20-REL-NEXT: OFFSET
# E20-REL-NEXT: {{^0*}}c IMAGE_REL_AMD64_ADDR32NB {{ *}}szName{{$}}
# E20-REL-NEXT: {{^0*}}1c IMAGE_REL_AMD64_ADDR32NB {{ *}}rgpv{{$}}
# E20-REL-NEXT: {{^0*}}20 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgszName{{$}}
# E20-REL-NEXT: {{^0*}}24 IMAGE_REL_AMD64_ADDR32NB {{ *}}rgwOrd{{$}}
# E20-REL-NEXT: {{^0*}}28 IMAGE_REL_AMD64_ADDR32NB {{ *}}dv{{$}}
# E20-REL-NEXT: {{^0*}}34 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00001{{$}}
# E20-REL-NEXT: {{^0*}}2c IMAGE_REL_AMD64_ADDR32NB {{ *}}fw{{$}}
# E20-REL-NEXT: {{^0*}}38 IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00002{{$}}
# E20-REL-NEXT: {{^0*}}30 IMAGE_REL_AMD64_ADDR32NB {{ *}}g1{{$}}
# E20-REL-NEXT: {{^0*}}3c IMAGE_REL_AMD64_ADDR32NB {{ *}}$N00003{{$}}
# E20-SYM: SYMBOL TABLE:
# E20-SYM-NEXT: [ 0](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x01008da4 @comp.id
# E20-SYM-NEXT: [ 1](sec -1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000810 @feat.00
# E20-SYM-NEXT: [ 2](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .edata
# E20-SYM-NEXT: [ 3](sec  2)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000000 .debug$S
# E20-SYM-NEXT: [ 4](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000046 szName
# E20-SYM-NEXT: [ 5](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000028 rgpv
# E20-SYM-NEXT: [ 6](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000034 rgszName
# E20-SYM-NEXT: [ 7](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000040 rgwOrd
# E20-SYM-NEXT: [ 8](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x0000004e $N00001
# E20-SYM-NEXT: [ 9](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000051 $N00002
# E20-SYM-NEXT: [10](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000063 $N00003
# E20-SYM-NEXT: [11](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 dv
# E20-SYM-NEXT: [12](sec  1)(fl 0x00)(ty   0)(scl   3) (nx 0) 0x00000054 fw
# E20-SYM-NEXT: [13](sec  0)(fl 0x00)(ty   0)(scl   2) (nx 0) 0x00000000 g1

## When: after the option warnings, before unresolved-symbol errors, and
## written even when the link then fails.
# RUN: env LLD_IN_TEST=1 not lld-link -dll -noentry undef.obj -export:main -out:u.dll -foo > u.txt 2>&1
# RUN: FileCheck --check-prefix=UNRES --input-file=u.txt %s
# RUN: ls u.lib u.exp
# UNRES:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
# UNRES-NEXT: {{^}}   Creating library u.lib and object u.exp{{$}}
# UNRES-NEXT: {{^}}undef.obj : error LNK2001: unresolved external symbol f{{$}}

## An export that cannot be resolved: no import library, no .exp.
# RUN: env LLD_IN_TEST=1 not lld-link -dll -noentry ex.obj -export:nosuch -out:v.dll > v.txt 2>&1
# RUN: FileCheck --check-prefix=UNEXP --input-file=v.txt %s
# RUN: not ls v.lib
# RUN: not ls v.exp
# UNEXP-NOT: Creating
# UNEXP:     nosuch

## A DLL without exports: neither file, no line.
# RUN: lld-link -dll -noentry plain.obj -out:w.dll > w.txt 2>&1
# RUN: count 0 < w.txt
# RUN: not ls w.lib
# RUN: not ls w.exp

## An .exe with exports gets both; the .exp names the .exe.
# RUN: lld-link -entry:main undef.obj ex.obj -export:g1 -out:x14.exe -force:unresolved > x.txt 2>&1
# RUN: FileCheck --check-prefix=EXE --input-file=x.txt %s
# EXE: {{^}}   Creating library x14.lib and object x14.exp{{$}}
# RUN: llvm-strings x14.exp | FileCheck --check-prefix=EXE-NAME %s
# EXE-NAME: {{^}}x14.exe{{$}}

## /DEF alone, no object (link.exe 14.51, probed): LNK4001, both files, then
## the link goes on: an .exe has no entry point (LNK1561); a DLL lists its
## entry point and its exports as unresolved, the exports named by the .exp
## (without its directory), and ends with LNK1120 on the DLL.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1561 -- lld-link -def:f.def -out:y.dll -machine:x64 > y.txt
# RUN: FileCheck --check-prefix=DEFONLY --input-file=y.txt %s
# RUN: ls y.lib y.exp
# DEFONLY:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# DEFONLY-NEXT: {{^}}   Creating library y.lib and object y.exp{{$}}
# DEFONLY-NEXT: {{^}}LINK : fatal error LNK1561: entry point must be defined{{$}}
# RUN: mkdir -p sub
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link -def:fd.def -out:sub/y3.dll -machine:x64 -dll \
# RUN:   | FileCheck --check-prefix=DEFDLL %s
# DEFDLL:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# DEFDLL-NEXT: {{^}}   Creating library sub/y3.lib and object sub/y3.exp{{$}}
# DEFDLL-NEXT: {{^}}LINK : error LNK2001: unresolved external symbol _DllMainCRTStartup{{$}}
# DEFDLL-NEXT: {{^}}y3.exp : error LNK2001: unresolved external symbol g1{{$}}
# DEFDLL-NEXT: {{^}}y3.exp : error LNK2001: unresolved external symbol g2{{$}}
# DEFDLL-NEXT: {{^}}sub/y3.dll : fatal error LNK1120: 3 unresolved externals{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link -def:fd.def -out:y5.dll -machine:x86 -dll -noentry \
# RUN:   | FileCheck --check-prefix=DEFDLL32 %s
# DEFDLL32:      {{^}}   Creating library y5.lib and object y5.exp{{$}}
# DEFDLL32-NEXT: {{^}}y5.exp : error LNK2001: unresolved external symbol _g1{{$}}
# DEFDLL32-NEXT: {{^}}y5.exp : error LNK2001: unresolved external symbol _g2{{$}}
# DEFDLL32-NEXT: {{^}}y5.dll : fatal error LNK1120: 2 unresolved externals{{$}}

## An export that cannot be resolved stops a link with objects before the
## import files, named by the .def (as given) or LINK, with LNK1120 on the
## import library (link.exe 14.51, probed).
# RUN: rm -f k32u.lib k32u.exp
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link -dll -noentry ex.obj -export:nosuch -out:k32u.dll \
# RUN:   | FileCheck --check-prefix=EXPUNRES %s
# RUN: not ls k32u.lib
# EXPUNRES:      {{^}}LINK : error LNK2001: unresolved external symbol nosuch{{$}}
# EXPUNRES-NEXT: {{^}}k32u.lib : fatal error LNK1120: 1 unresolved externals{{$}}
# EXPUNRES-NOT:  Creating
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link -dll -noentry ex.obj -def:fu.def -out:k32v.dll \
# RUN:   | FileCheck --check-prefix=DEFUNRES %s
# DEFUNRES:      {{^}}fu.def : error LNK2001: unresolved external symbol nosuch2{{$}}
# DEFUNRES-NEXT: {{^}}k32v.lib : fatal error LNK1120: 1 unresolved externals{{$}}

#--- fu.def
EXPORTS
  g1
  nosuch2

#--- fd.def
EXPORTS
  g1
  g2 @3

#--- ex.s
.text
.globl g1
g1:
  ret
.globl g2
g2:
  ret
.data
.globl dv
dv:
  .long 0
.section .drectve,"yn"
.ascii " /EXPORT:dv,DATA /EXPORT:g1"

#--- ex32.s
.text
.globl _g1
_g1:
  ret
.data
.globl _dv
_dv:
  .long 0
.section .drectve,"yn"
.ascii " /EXPORT:_dv,DATA /EXPORT:_g1"

#--- undef.s
.text
.globl main
main:
  call f
  ret

#--- plain.s
.text
.globl p
p:
  ret

#--- f.def
EXPORTS
  g1 @3 NONAME
  dv DATA
  g2 PRIVATE
  g3=g2 @5
