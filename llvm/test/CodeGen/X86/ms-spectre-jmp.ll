; CL-SPECTRE: cl /Qspectre-jmp ("ms-spectre-jmp"): int3 after every
; unconditional jump on x64, none after a return; nothing on x86.
; RUN: llc -mtriple=x86_64-pc-windows-msvc < %s | FileCheck %s --check-prefix=X64
; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s --check-prefix=X86
; X86-NOT: int3

declare void @ext(i32)

define void @tail(i32 %x) #0 {
; X64-LABEL: tail:
; X64:       jmp ext
; X64-NEXT:  int3
  %y = add i32 %x, 1
  tail call void @ext(i32 %y)
  ret void
}

define void @tail_ind(ptr %f) #0 {
; X64-LABEL: tail_ind:
; X64:       jmpq *%rcx
; X64-NEXT:  int3
  tail call void %f()
  ret void
}

define i32 @ret(i32 %x) #0 {
; X64-LABEL: ret:
; X64:       retq
; X64-NOT:   int3
  %y = add i32 %x, 1
  ret i32 %y
}

; With /Qspectre-load the return becomes a jump: still no int3 after it.
define i32 @ret_load(i32 %x) #1 {
; X64-LABEL: ret_load:
; X64:       rex64 jmpq *%r11
; X64-NOT:   int3
  %y = add i32 %x, 1
  ret i32 %y
}

attributes #0 = { "ms-spectre-jmp" }
attributes #1 = { "ms-spectre-jmp" "ms-spectre-load"="cf" }
