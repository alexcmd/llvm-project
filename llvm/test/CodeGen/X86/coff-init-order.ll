; RUN: llc -mtriple=x86_64-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=x86_64-windows-msvc -filetype=obj -o %t.obj %s
; RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
; RUN: llc -mtriple=x86_64-windows-gnu < %s | FileCheck %s --check-prefix=GNU

; The entries of llvm.global_ctors keep their order: one without a key that
; follows a keyed one goes into a new section, not back into the first. The same
; holds for pointers with "ms-init-order", in each section by name.

$k1 = comdat any
$k2 = comdat any
@k1 = linkonce_odr global i32 0, comdat
@k2 = linkonce_odr global i32 0, comdat

@p1 = internal constant ptr @f1, section ".CRT$XDU" "ms-init-order"
@p2 = internal constant ptr @f2, section ".CRT$XDU", comdat($k1) "ms-init-order"
@p3 = internal constant ptr @f3, section ".CRT$XDU" "ms-init-order"
@p4 = internal constant ptr @f4, section ".CRT$XDU" "ms-init-order"
; Not an initializer pointer of the compiler: always in the plain section.
@p5 = internal constant ptr @f5, section ".CRT$XDU"

@llvm.global_ctors = appending global [6 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @f1, ptr null }, { i32, ptr, ptr } { i32 65535, ptr @f2, ptr @k1 }, { i32, ptr, ptr } { i32 65535, ptr @f3, ptr null }, { i32, ptr, ptr } { i32 65535, ptr @f4, ptr null }, { i32, ptr, ptr } { i32 65535, ptr @f5, ptr @k2 }, { i32, ptr, ptr } { i32 200, ptr @f6, ptr null }]

declare void @f1()
declare void @f2()
declare void @f3()
declare void @f4()
declare void @f5()
declare void @f6()

; CHECK:      .section .CRT$XDU,"dr"{{$}}
; CHECK:      .quad f1
; CHECK:      .section .CRT$XDU,"dr",associative,k1
; CHECK:      .quad f2
; CHECK:      .section .CRT$XDU,"dr",unique,1
; CHECK:      .quad f3
; CHECK-NOT:  .section
; CHECK:      .quad f4
; CHECK:      .section .CRT$XDU,"dr"{{$}}
; CHECK:      .quad f5
; CHECK:      .section .CRT$XCC,"dr",unique,0
; CHECK:      .quad f6
; CHECK:      .section .CRT$XCU,"dr",unique,0
; CHECK:      .quad f1
; CHECK:      .section .CRT$XCU,"dr",associative,k1,unique,0
; CHECK:      .quad f2
; CHECK:      .section .CRT$XCU,"dr",unique,2
; CHECK:      .quad f3
; CHECK-NOT:  .section
; CHECK:      .quad f4
; CHECK:      .section .CRT$XCU,"dr",associative,k2,unique,0
; CHECK:      .quad f5

; GNU-NOT:    unique,1
