; CL-SPECTRE: cl /Qspectre-load ("ms-spectre-load"="all") and
; /Qspectre-load-cf ("cf"), X86MSSpectreHardening.cpp.
; RUN: llc -mtriple=x86_64-pc-windows-msvc -verify-machineinstrs < %s | FileCheck %s --check-prefix=X64
; RUN: llc -mtriple=i686-pc-windows-msvc -verify-machineinstrs < %s | FileCheck %s --check-prefix=X86
; RUN: llc -mtriple=x86_64-pc-windows-msvc -O0 < %s | FileCheck %s --check-prefix=X64O0

@g = global i32 0
@fp = global ptr null

; "all": an LFENCE after every load; the return is pop, lfence, jmp.
define i32 @all_load(ptr %p) #0 {
; X64-LABEL: all_load:
; X64:       movl (%rcx), %eax
; X64-NEXT:  lfence
; X64:       popq %r11
; X64-NEXT:  lfence
; X64-NEXT:  rex64 jmpq *%r11
; X64-NOT:   retq
; X86-LABEL: _all_load:
; X86:       movl 4(%esp), %eax
; X86-NEXT:  lfence
; X86:       lfence
; X86:       popl %ecx
; X86-NEXT:  lfence
; X86-NEXT:  jmpl *%ecx
; X86-NOT:   retl
; X64O0-LABEL: all_load:
; X64O0:     lfence
; X64O0:     popq %r11
; X64O0-NEXT: lfence
; X64O0-NEXT: rex64 jmpq *%r11
  %v = load i32, ptr %p
  %w = add i32 %v, 1
  ret i32 %w
}

; "cf": no LFENCE after a plain load, only the return.
define i32 @cf_load() #1 {
; X64-LABEL: cf_load:
; X64:       movl g(%rip), %eax
; X64-NEXT:  popq %r11
; X64-NEXT:  lfence
; X64-NEXT:  rex64 jmpq *%r11
; X86-LABEL: _cf_load:
; X86:       movl _g, %eax
; X86-NEXT:  popl %ecx
; X86-NEXT:  lfence
; X86-NEXT:  jmpl *%ecx
  %v = load i32, ptr @g
  ret i32 %v
}

; A call through memory: the target is loaded into a register, LFENCE, call
; the register (cl: mov r11, [m]; lfence; call r11).
define i32 @cf_call(ptr %pp, i32 %x) #1 {
; X64-LABEL: cf_call:
; X64:       movq (%rax), %r11
; X64-NEXT:  lfence
; X64-NEXT:  callq *%r11
; X86-LABEL: _cf_call:
; X86:       movl (%eax), %ecx
; X86-NEXT:  lfence
; X86-NEXT:  calll *%ecx
  %f = load ptr, ptr %pp
  %r = call i32 %f(i32 %x)
  %s = add i32 %r, 1
  ret i32 %s
}

; A tail call through memory: xor twice, lfence, jmp (through a register
; loaded before: lfence after the load).
define void @cf_tail(ptr %pp) #1 {
; X64-LABEL: cf_tail:
; X64:       lfence
; X64-NEXT:  rex64 jmpq *
  %f = load ptr, ptr %pp
  tail call void %f()
  ret void
}

; A tail call through a global: the double xor keeps r11.
define void @cf_gtail() #1 {
; X64-LABEL: cf_gtail:
; X64:       xorq fp(%rip), %r11
; X64-NEXT:  xorq fp(%rip), %r11
; X64-NEXT:  lfence
; X64-NEXT:  rex64 jmpq *fp(%rip)
  %f = load ptr, ptr @fp
  tail call void %f()
  ret void
}

; stdcall: pop, lfence, add esp, jmp.
define x86_stdcallcc i32 @cf_std(i32 %a, i32 %b) #1 {
; X86-LABEL: _cf_std@8:
; X86:       popl %ecx
; X86-NEXT:  lfence
; X86-NEXT:  addl $8, %esp
; X86-NEXT:  jmpl *%ecx
  %s = add i32 %a, %b
  ret i32 %s
}

; No attribute (spectre(nomitigation)): nothing.
define i32 @off(ptr %p) {
; X64-LABEL: off:
; X64-NOT:   lfence
; X64:       retq
  %v = load i32, ptr %p
  ret i32 %v
}

attributes #0 = { "ms-spectre-load"="all" }
attributes #1 = { "ms-spectre-load"="cf" }
