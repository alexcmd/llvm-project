; The types of labels, and the difference of two labels.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

near_ptr typedef ptr proc
codetype typedef proto

.data
dq type near, type first, type codetype, type near_ptr
dq offset first
dd second - first

.code
first:
mov eax, type proc
mov rax, second - first
add ebx, second - first
jmp near ptr second
jmp second
call near ptr rbx
call near ptr [rbx]
call codetype ptr outer
second:
ret
extern outer:proc
end

; CHECK:      0000000000000000 <first>:
; CHECK-NEXT: 0: b8 08 ff 00 00 mov eax, 0xff08
; CHECK-NEXT: 5: 48 b8 25 00 00 00 00 00 00 00 movabs rax, 0x25
; CHECK-NEXT: f: 81 c3 25 00 00 00 add ebx, 0x25
; CHECK-NEXT: 15: e9 0b 00 00 00 jmp 0x25 <first+0x25>
; CHECK-NEXT: 1a: eb 09 jmp 0x25 <first+0x25>
; CHECK-NEXT: 1c: ff d3 call rbx
; CHECK-NEXT: 1e: ff 13 call qword ptr [rbx]
; CHECK-NEXT: 20: e8 00 00 00 00 call 0x25 <first+0x25>
; CHECK-NEXT: 0000000000000021: IMAGE_REL_AMD64_REL32 outer
; CHECK-NEXT: 25: c3 ret
; CHECK-DATA:      0000 08ff0000 00000000 08ff0000 00000000 ................
; CHECK-DATA-NEXT: 0010 08ff0000 00000000 08000000 00000000 ................
; CHECK-DATA-NEXT: 0020 00000000 00000000 25000000 ........%...
