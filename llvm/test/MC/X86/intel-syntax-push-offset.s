// A push of a symbolic immediate has the default operand size in Intel syntax:
// in 32-bit mode it was matched as the 16-bit push (66 6A), which COFF cannot
// relocate (clang-cl /FA /c for x86 assembles its own Intel listing).

// RUN: llvm-mc -triple i686-pc-windows-msvc -show-encoding %s | FileCheck %s --check-prefix=ASM32
// RUN: llvm-mc -triple i686-pc-windows-msvc -filetype=obj %s -o %t.obj
// RUN: llvm-objdump -dr --no-show-raw-insn %t.obj | FileCheck %s --check-prefix=OBJ32
// RUN: llvm-objdump -d %t.obj | FileCheck %s --check-prefix=BYTES32
// RUN: llvm-mc -triple i686-pc-linux-gnu -filetype=obj %s -o %t.o
// RUN: llvm-objdump -dr --no-show-raw-insn %t.o | FileCheck %s --check-prefix=ELF32
// RUN: llvm-mc -triple x86_64-pc-windows-msvc -show-encoding %s | FileCheck %s --check-prefix=ASM64

.intel_syntax noprefix
.text

// ASM32-NOT: pushw
// ASM32: pushl $_arr
// ASM32: pushl $_arr+4
// ASM32: pushl $"??_C@_03FIKCJHKP@abc?$AA@"
// ASM32: pushl $3

// ASM64: pushq $_arr
// ASM64: pushq $_arr+4
// ASM64: pushq $"??_C@_03FIKCJHKP@abc?$AA@"
// ASM64: pushq $3

// OBJ32:      pushl
// OBJ32-NEXT: IMAGE_REL_I386_DIR32 _arr
// OBJ32-NEXT: pushl $0x4
// OBJ32-NEXT: IMAGE_REL_I386_DIR32 _arr
// OBJ32-NEXT: pushl
// OBJ32-NEXT: IMAGE_REL_I386_DIR32 ??_C@_03FIKCJHKP@abc?$AA@
// OBJ32-NEXT: pushl $0x3

// BYTES32:      68 00 00 00 00
// BYTES32-NEXT: 68 04 00 00 00
// BYTES32-NEXT: 68 00 00 00 00
// BYTES32-NEXT: 6a 03

// ELF32:      pushl
// ELF32-NEXT: R_386_32 _arr
// ELF32-NEXT: pushl $0x4
// ELF32-NEXT: R_386_32 _arr

push offset _arr
push offset _arr+4
push offset "??_C@_03FIKCJHKP@abc?$AA@"
push 3
