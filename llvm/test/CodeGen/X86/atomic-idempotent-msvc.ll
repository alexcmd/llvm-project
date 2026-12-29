; An atomic operation that keeps the value of its location still writes it for
; MSVC targets (cl 14.51, observed): code that touches pages relies on it.
; Elsewhere it is a fence and, where the result is used, a load.
; RUN: llc < %s -mtriple=x86_64-pc-windows-msvc | FileCheck %s --check-prefixes=MSVC,X64
; RUN: llc < %s -mtriple=i686-pc-windows-msvc | FileCheck %s --check-prefixes=MSVC,X86
; RUN: llc < %s -mtriple=x86_64-pc-linux-gnu | FileCheck %s --check-prefix=OTHER
; RUN: llc < %s -mtriple=x86_64-pc-windows-gnu | FileCheck %s --check-prefix=OTHER

define void @or32_nouse(ptr %p) nounwind {
; MSVC-LABEL: or32_nouse:
; X64:         lock orl $0, (%rcx)
; X64-NEXT:    retq
; X86:         movl {{[0-9]+}}(%esp), %[[P:[a-z]+]]
; X86:         lock orl $0, (%[[P]])
; X86-NEXT:    retl
; OTHER-LABEL: or32_nouse:
; OTHER:       lock orl $0, {{(-[0-9]+)?}}(%rsp)
  atomicrmw or ptr %p, i32 0 seq_cst
  ret void
}

define void @add32_nouse(ptr %p) nounwind {
; MSVC-LABEL: add32_nouse:
; X64:         lock {{orl|addl}} $0, (%rcx)
; X86:         lock {{orl|addl}} $0, (%e{{[a-d]}}x)
; OTHER-LABEL: add32_nouse:
; OTHER:       lock orl $0, {{(-[0-9]+)?}}(%rsp)
  atomicrmw add ptr %p, i32 0 seq_cst
  ret void
}

define i32 @or32_used(ptr %p) nounwind {
; MSVC-LABEL: or32_used:
; MSVC:        xorl %eax, %eax
; X64-NEXT:    lock xaddl %eax, (%rcx)
; X86:         lock xaddl %eax, (%e{{[b-d]}}x)
; OTHER-LABEL: or32_used:
; OTHER:       lock orl $0, {{(-[0-9]+)?}}(%rsp)
; OTHER-NEXT:  movl (%{{rdi|rcx}}), %eax
  %r = atomicrmw or ptr %p, i32 0 seq_cst
  ret i32 %r
}

; Not idempotent, and a plain fence: the same code everywhere.
define void @or32_five(ptr %p) nounwind {
; MSVC-LABEL: or32_five:
; MSVC:        lock orl $5, (%
; OTHER-LABEL: or32_five:
; OTHER:       lock orl $5, (%
  atomicrmw or ptr %p, i32 5 seq_cst
  ret void
}

define void @singlethread(ptr %p) nounwind {
; MSVC-LABEL: singlethread:
; MSVC-NOT:    lock
; MSVC:        ret
; OTHER-LABEL: singlethread:
; OTHER-NOT:   lock
; OTHER:       ret
  atomicrmw or ptr %p, i32 0 syncscope("singlethread") seq_cst
  ret void
}
