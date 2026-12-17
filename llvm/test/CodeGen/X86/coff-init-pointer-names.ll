; RUN: llc -mtriple=x86_64-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=x86_64-windows-gnu < %s | FileCheck %s --check-prefix=GNU
; RUN: llc -mtriple=x86_64-linux-gnu < %s | FileCheck %s --check-prefix=ELF

; "ms-init-pointer" on a dynamic initializer lists the symbols of its pointer in
; .CRT$XCU, one for each variable the function initializes. A name the module
; already has gets no second definition.

@llvm.global_ctors = appending global [2 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @one, ptr null }, { i32, ptr, ptr } { i32 65535, ptr @two, ptr null }]
@taken = global i32 1

define internal void @one() "ms-init-pointer"="?a$initializer$@@3P6AXXZEA;?b$initializer$@@3P6AXXZEA" {
  ret void
}

define internal void @two() "ms-init-pointer"="taken;?a$initializer$@@3P6AXXZEA;?c$initializer$@@3P6AXXZEA" {
  ret void
}

; CHECK:      .section .CRT$XCU,"dr"
; CHECK-NEXT: .p2align 3
; CHECK-NEXT: "?a$initializer$@@3P6AXXZEA":
; CHECK-NEXT: "?b$initializer$@@3P6AXXZEA":
; CHECK-NEXT: .quad one
; CHECK-NEXT: "?c$initializer$@@3P6AXXZEA":
; CHECK-NEXT: .quad two

; GNU-LABEL: .section .ctors
; GNU:       .quad two

; ELF-NOT: $initializer$
