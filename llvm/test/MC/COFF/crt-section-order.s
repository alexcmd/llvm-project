# RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj %s -o %t.obj
# RUN: llvm-readobj --sections %t.obj | FileCheck %s

## The writer numbers the .CRT$X? sections next to each other, after the other sections, in the order of the source: cl writes them so.
## An associative one whose section is not numbered yet goes last (link.exe 2017 cannot handle a forward reference).
## The linker runs the pointers of .CRT$X? in the order of the section numbers.
## Sections in the source: .CRT$XCU (8 bytes), an associative one (16), .CRT$XCU again (24).

# CHECK:      Number: 1
# CHECK-NEXT: Name: .text
# CHECK:      Name: .data
# CHECK:      Name: .bss
# CHECK:      Name: .data
# CHECK:      Name: .rdata
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 8
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 16
# CHECK:      Name: .CRT$XCU
# CHECK:      RawDataSize: 24
# CHECK:      Name: .CRT$XCL
# CHECK:      Name: .rdata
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
