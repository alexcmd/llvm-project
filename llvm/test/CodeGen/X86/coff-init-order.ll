; RUN: llc -mtriple=x86_64-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=x86_64-windows-msvc -filetype=obj -o %t.obj %s
; RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
; RUN: llc -mtriple=x86_64-windows-msvc < %s | llvm-mc -triple x86_64-windows-msvc -filetype=obj -o %t2.obj -
; RUN: llvm-readobj -r %t2.obj | FileCheck %s --check-prefix=OBJ

; The linker runs the pointers of a .CRT$X? section in the order of the sections of the object.
; A section that comes back after another one of the same name, in llvm.global_ctors or as a global, gets a section of its own.
; The object writer numbers the .CRT$X? sections next to each other, in the order of the emission, as cl writes them.

$k1 = comdat any
$k2 = comdat any
@k1 = linkonce_odr global i32 0, comdat
@k2 = linkonce_odr global i32 0, comdat

@p1 = internal constant ptr @f1, section ".CRT$XDU"
@p2 = internal constant ptr @f2, section ".CRT$XDU", comdat($k1)
@p3 = internal constant ptr @f3, section ".CRT$XDU"
@p4 = internal constant ptr @f4, section ".CRT$XDU"

@llvm.global_ctors = appending global [4 x { i32, ptr, ptr }] [
  { i32, ptr, ptr } { i32 65535, ptr @g1, ptr null },
  { i32, ptr, ptr } { i32 65535, ptr @g2, ptr @k2 },
  { i32, ptr, ptr } { i32 65535, ptr @g3, ptr null },
  { i32, ptr, ptr } { i32 65535, ptr @g4, ptr @k2 }]

declare void @f1()
declare void @f2()
declare void @f3()
declare void @f4()
declare void @g1()
declare void @g2()
declare void @g3()
declare void @g4()

; CHECK:        .section        .CRT$XDU,"dr"{{$}}
; CHECK:        .quad   f1
; CHECK:        .section        .CRT$XDU,"dr",associative,k1
; CHECK:        .quad   f2
; CHECK:        .section        .CRT$XDU,"dr",unique,1
; CHECK:        .quad   f3
; CHECK:        .quad   f4
; CHECK:        .section        .CRT$XCU,"dr",unique,0
; CHECK:        .quad   g1
; CHECK:        .section        .CRT$XCU,"dr",associative,k2,unique,0
; CHECK:        .quad   g2
; CHECK:        .section        .CRT$XCU,"dr",unique,2
; CHECK:        .quad   g3
; CHECK:        .section        .CRT$XCU,"dr",associative,k2,unique,3
; CHECK:        .quad   g4

; OBJ:      Section ({{[0-9]+}}) .CRT$XDU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 f1 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XDU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 f2 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XDU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 f3 ({{[0-9]+}})
; OBJ-NEXT:   0x8 IMAGE_REL_AMD64_ADDR64 f4 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 g1 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 g2 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 g3 ({{[0-9]+}})
; OBJ-NEXT: }
; OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
; OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 g4 ({{[0-9]+}})
; OBJ-NEXT: }
