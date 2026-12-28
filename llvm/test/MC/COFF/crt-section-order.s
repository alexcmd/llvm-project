# RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj %s -o %t.obj
# RUN: llvm-readobj --sections %t.obj | FileCheck %s

## The writer numbers associative sections last: link.exe wants them after the
## section they refer to. But the linker sorts the initializer pointers of an
## object by section number, so a .CRT$X? section without a COMDAT that follows
## an associative one of the same name stays behind it.

# CHECK:      Number: 1
# CHECK-NEXT: Name: .text
# CHECK:      Name: .data
# CHECK:      Name: .bss
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 8
# CHECK:      Name: .data
# CHECK:      Name: .CRT$XCL
# CHECK:      Name: .rdata
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 16
# CHECK:      Name: .rdata
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 24
# CHECK-NOT:  Name:

        .section .CRT$XCU,"dr",unique,0
        .quad 0
        .section .data,"dw",discard,x
        .globl x
x:      .quad 0
        .section .CRT$XCU,"dr",associative,x
        .quad 0, 0
        .section .rdata,"dr",associative,x
        .quad 0
        .section .CRT$XCU,"dr",unique,1
        .quad 0, 0, 0
        .section .CRT$XCL,"dr"
        .quad 0
        .section .rdata,"dr",unique,1
        .quad 0
