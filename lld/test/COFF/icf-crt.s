# REQUIRES: x86
# RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj %s -o %t.obj
# RUN: lld-link /entry:main /subsystem:console /opt:ref /opt:icf /out:%t.exe %t.obj
# RUN: llvm-readobj --sections %t.exe | FileCheck %s

## The initializers of two inline variables are identical and fold, but the CRT
## must call the function once for each variable: both pointers stay.

# CHECK:      Name: .text
# CHECK-NEXT: VirtualSize: 0x11
# CHECK:      Name: .CRT
# CHECK-NEXT: VirtualSize: 0x10

        .text
        .globl main
main:
        ret

        .section .bss,"bw",discard,x
        .globl x
x:      .zero 4
        .section .bss,"bw",discard,y
        .globl y
y:      .zero 4

        .section .text,"xr",associative,x
        .p2align 4
initx:  ret
        .section .text,"xr",associative,y
        .p2align 4
inity:  ret

        .section .CRT$XCU,"dr",associative,x
        .p2align 3
        .quad initx
        .section .CRT$XCU,"dr",associative,y
        .p2align 3
        .quad inity

## clang writes this table; without it no data section folds.
        .addrsig

        .section .drectve,"yn"
        .ascii " /include:x /include:y"
