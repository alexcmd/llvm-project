# REQUIRES: x86
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj %s -o %t.obj
# RUN: lld-link /entry:main /subsystem:console /opt:ref /opt:icf /out:%t.exe %t.obj
# RUN: llvm-readobj --sections %t.exe | FileCheck %s

## The initializers of the two inline variables are identical and fold, but the CRT calls the function once for each variable.
## So the two .CRT$XCU pointer sections stay apart, although they are identical: one initializer was lost when they folded.
## link.exe keeps both too (14.51: 16 bytes under /OPT:ICF).

# CHECK:      Name: .text
# CHECK-NEXT: VirtualSize: 0x11
# CHECK:      Name: .CRT
# CHECK-NEXT: VirtualSize: 0x10

        .def     main; .scl    2; .type   32; .endef
        .globl main
main:
        call initx
        call inity
        ret

        .section .data,"dw",discard,x
        .globl x
x:      .zero 4
        .section .data,"dw",discard,y
        .globl y
y:      .zero 4

        .section .text,"xr",associative,x
        .p2align 4
        .def     initx; .scl    2; .type   32; .endef
        .globl initx
initx:
        ret
        .section .text,"xr",associative,y
        .p2align 4
        .def     inity; .scl    2; .type   32; .endef
        .globl inity
inity:
        ret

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
