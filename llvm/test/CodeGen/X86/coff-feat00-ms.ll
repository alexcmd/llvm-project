; The module flag ms-feat00 (clang-cl: the @feat.00 bits cl 14.51 sets, e.g.
; 0x80010190 by default on x64) is or-ed into the bits LLVM derives itself.
; RUN: llc -mtriple=x86_64-pc-windows-msvc %s -o - | FileCheck --check-prefix=X64 %s
; RUN: llc -mtriple=i686-pc-windows-msvc %s -o - | FileCheck --check-prefix=X86 %s
; X64: @feat.00 = 2147549584
; X86: @feat.00 = 2147549585

define void @f() {
  ret void
}

!llvm.module.flags = !{!0}
!0 = !{i32 7, !"ms-feat00", i32 -2147417712}
