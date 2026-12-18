; PROTO, also as a type; EXTERNDEF and PUBLIC.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA
; RUN: llvm-objdump -t %t.obj | FileCheck %s --check-prefix=CHECK-SYM

binary typedef proto :dword, :dword
binary_ptr typedef ptr binary

sum proto c :dword, :ptr dword
rest proto c :dword, :vararg
named proto a1:qword, a2:word
add2 proto binary
externdef here:proc, elsewhere:dword, not_used:qword
extern other:binary
public constant

constant equ 5

.data
table binary_ptr add2, other
dq sum

.code
here proc
  call sum
  call rest
  call named
  call add2
  call binary_ptr ptr [rbx]
  mov eax, elsewhere
  ret
here endp
sum proc a1:dword, a2:ptr dword
  ret
sum endp
end

; CHECK:      0000000000000000 <here>:
; CHECK-NEXT: 0: e8 18 00 00 00 call 0x1d <sum>
; CHECK-NEXT: 5: e8 00 00 00 00 call 0xa <here+0xa>
; CHECK-NEXT: 0000000000000006: IMAGE_REL_AMD64_REL32 rest
; CHECK-NEXT: a: e8 00 00 00 00 call 0xf <here+0xf>
; CHECK-NEXT: 000000000000000b: IMAGE_REL_AMD64_REL32 named
; CHECK-NEXT: f: e8 00 00 00 00 call 0x14 <here+0x14>
; CHECK-NEXT: 0000000000000010: IMAGE_REL_AMD64_REL32 add2
; CHECK-NEXT: 14: ff 13 call qword ptr [rbx]
; CHECK-NEXT: 16: 8b 05 00 00 00 00 mov eax, dword ptr [rip] # 0x1c <here+0x1c>
; CHECK-NEXT: 0000000000000018: IMAGE_REL_AMD64_REL32 elsewhere
; CHECK-NEXT: 1c: c3 ret
; CHECK:      000000000000001d <sum>:
; CHECK-NEXT: 1d: 55 push rbp
; CHECK-NEXT: 1e: 48 8b ec mov rbp, rsp
; CHECK-NEXT: 21: c9 leave
; CHECK-NEXT: 22: c3 ret
; CHECK-DATA:      0000 00000000 00000000 00000000 00000000 ................
; CHECK-DATA-NEXT: 0010 00000000 00000000 ........
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} other
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} rest
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} named
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} add2
; CHECK-SYM-DAG: {{.*}}(ty 0)(scl 2) (nx 0) 0x{{[0-9a-f]+}} elsewhere
; CHECK-SYM-DAG: {{.*}}(ty 0)(scl 2) (nx 0) 0x{{[0-9a-f]+}} constant
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} here
; CHECK-SYM-DAG: {{.*}}(ty 20)(scl 2) (nx 0) 0x{{[0-9a-f]+}} sum
