# REQUIRES: aarch64
## ARM64EC .exp files as link.exe 14.51 writes them (measured): X.exp, machine
## ARM64EC, with the EC exports laid out by internal name ("#g1" before "dv":
## g1 takes ordinal 1), an x64 entry thunk EXP+#g1 per code export in
## .hexpthk (listed in .gfids$y and described in a second .debug$S), and
## X.a64n.exp, machine ARM64, for the native exports (none here); rgpv
## reserves the functions of both.
# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=arm64ec-windows ex.s -o ex.obj
# RUN: llvm-mc -filetype=obj -triple=arm64ec-windows %S/Inputs/loadconfig-arm64ec.s -o loadconfig-arm64ec.obj
# RUN: lld-link -machine:arm64ec -dll -noentry ex.obj loadconfig-arm64ec.obj -out:a2.dll \
# RUN:   | FileCheck --check-prefix=MSG %s
# MSG: {{^}}   Creating library a2.lib and object a2.exp{{$}}

# RUN: llvm-readobj --coff-exports a2.dll | FileCheck --check-prefix=DLL %s
# DLL:      Ordinal: 1
# DLL-NEXT: Name: g1
# DLL:      Ordinal: 2
# DLL-NEXT: Name: dv

# RUN: llvm-readobj --file-headers --sections --relocations --symbols a2.exp | FileCheck --check-prefix=EXP %s
# EXP:      Machine: IMAGE_FILE_MACHINE_ARM64EC (0xA641)
# EXP-NEXT: SectionCount: 5
# EXP-NEXT: TimeDateStamp: {{.*}}(0xFFFFFFFF)
# EXP:      Name: .edata
# EXP:      RawDataSize: 73
# EXP:      Name: .debug$S
# EXP:      Name: .hexpthk
# EXP:      RawDataSize: 16
# EXP:      Characteristics [ (0x60508020)
# EXP:      Name: .gfids$y
# EXP:      RawDataSize: 4
# EXP:      Characteristics [ (0x40300040)
# EXP:      Name: .debug$S
# EXP:      Relocations [
# EXP-NEXT:   Section (1) .edata {
# EXP-NEXT:     0xC {{.*}} szName
# EXP-NEXT:     0x1C {{.*}} rgpv
# EXP-NEXT:     0x20 {{.*}} rgszName
# EXP-NEXT:     0x24 {{.*}} rgwOrd
# EXP-NEXT:     0x28 {{.*}} EXP+#g1
# EXP-NEXT:     0x30 {{.*}} $N00002
# EXP-NEXT:     0x2C {{.*}} dv
# EXP-NEXT:     0x34 {{.*}} $N00001
# EXP-NEXT:   }
# EXP-NEXT:   Section (3) .hexpthk {
# EXP-NEXT:     0xA {{.*}} #g1
# EXP-NEXT:   }
# EXP-NEXT:   Section (5) .debug$S {
# EXP-NEXT:     0x1C {{.*}} EXP+#g1
# EXP-NEXT:     0x20 {{.*}} EXP+#g1
# EXP-NEXT:   }
# EXP:      Name: $N00002
# EXP-NEXT: Value: 70
# EXP:      Name: $N00001
# EXP-NEXT: Value: 67
# EXP:      Name: #g1
# EXP:      Name: dv
# EXP:      Name: EXP+#g1
# EXP-NEXT: Value: 0
# EXP-NEXT: Section: .hexpthk (3)
# EXP-NEXT: BaseType: Null (0x0)
# EXP-NEXT: ComplexType: Function (0x2)
# EXP-NEXT: StorageClass: External (0x2)

# RUN: llvm-objdump -s -j .edata -j .hexpthk -j '.gfids$y' a2.exp | FileCheck --check-prefix=DATA %s
# DATA:      Contents of section .edata:
# DATA-NEXT:  0000 00000000 ffffffff 00000000 00000000
# DATA-NEXT:  0010 01000000 02000000 02000000 00000000
# DATA-NEXT:  0020 00000000 00000000 00000000 00000000
# DATA-NEXT:  0030 00000000 00000000 01000000 61322e64
# DATA-NEXT:  0040 6c6c0067 31006476 00
# DATA:      Contents of section .hexpthk:
# DATA-NEXT:  0000 488bc448 89582055 5de90000 0000cccc
# DATA:      Contents of section .gfids$y:
# DATA-NEXT:  0000 0c000000

# RUN: llvm-readobj --file-headers --sections --symbols a2.a64n.exp | FileCheck --check-prefix=NATIVE %s
# NATIVE:      Machine: IMAGE_FILE_MACHINE_ARM64 (0xAA64)
# NATIVE-NEXT: SectionCount: 2
# NATIVE:      Name: .edata
# NATIVE:      RawDataSize: 55
# NATIVE:      Name: szName
# NATIVE-NEXT: Value: 48
# NATIVE:      Name: rgpv
# NATIVE-NEXT: Value: 40
# NATIVE-NOT:  rgszName

#--- ex.s
.text
.globl "#g1"
.p2align 2
"#g1":
  ret
.data
.globl dv
.p2align 2
dv:
  .word 0
.section .drectve,"yn"
.ascii " /EXPORT:dv,DATA /EXPORT:#g1"
