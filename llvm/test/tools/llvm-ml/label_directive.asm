; name LABEL type: a name for the current address. Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s --check-prefix=DATA
; RUN: llvm-objdump -d -r --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s
; RUN: llvm-ml64 /nologo /c /Zi /Fo %t.z.obj %s
; RUN: llvm-readobj --symbols %t.z.obj | FileCheck %s --check-prefix=SYM

S1 STRUCT
 a dword ?
 b byte 5 dup (?)
S1 ENDS

PUBLIC pubdata

.data
bytes LABEL byte
words label WORD
structs LABEL S1
pointers LABEL ptr dword
pubdata LABEL sdword
 dword 11223344h, 55667788h, 0, 0

.code
f PROC
 mov al, bytes
 mov ax, words
 mov eax, structs.a
 mov cl, structs.b[1]
 mov rdx, pointers
 mov eax, pubdata
 mov eax, TYPE structs
 mov eax, SIZEOF words
 mov eax, LENGTHOF words
 mov ax, words[2]
 jmp there
 mov eax, constant
constant LABEL dword
 dword 99
there LABEL near
 ret
f ENDP

END

; DATA:      Contents of section .data:
; DATA-NEXT: 0000 44332211 88776655 00000000 00000000

; CHECK:      <f>:
; CHECK-NEXT: 0: mov al, byte ptr [rip] # 0x6 <f+0x6>
; CHECK-NEXT: 0000000000000002: IMAGE_REL_AMD64_REL32 bytes
; CHECK-NEXT: 6: mov ax, word ptr [rip] # 0xd <f+0xd>
; CHECK-NEXT: 0000000000000009: IMAGE_REL_AMD64_REL32 words
; CHECK-NEXT: d: mov eax, dword ptr [rip] # 0x13 <f+0x13>
; CHECK-NEXT: 000000000000000f: IMAGE_REL_AMD64_REL32 structs
; CHECK-NEXT: 13: mov cl, byte ptr [rip + 0x5] # 0x1e <f+0x1e>
; CHECK-NEXT: 0000000000000015: IMAGE_REL_AMD64_REL32 structs
; CHECK-NEXT: 19: mov rdx, qword ptr [rip] # 0x20 <f+0x20>
; CHECK-NEXT: 000000000000001c: IMAGE_REL_AMD64_REL32 pointers
; CHECK-NEXT: 20: mov eax, dword ptr [rip] # 0x26 <f+0x26>
; CHECK-NEXT: 0000000000000022: IMAGE_REL_AMD64_REL32 pubdata
; CHECK-NEXT: 26: mov eax, 0x9
; CHECK-NEXT: 2b: mov eax, 0x2
; CHECK-NEXT: 30: mov eax, 0x1
; CHECK-NEXT: 35: mov ax, word ptr [rip + 0x2] # 0x3e <f+0x3e>
; CHECK-NEXT: 0000000000000038: IMAGE_REL_AMD64_REL32 words
; CHECK-NEXT: 3c: jmp 0x48 <constant+0x4>
; CHECK-NEXT: 3e: mov eax, dword ptr [rip] # 0x44 <constant>
; CHECK-NEXT: 0000000000000040: IMAGE_REL_AMD64_REL32 constant
; CHECK:      <constant>:
; CHECK-NEXT: 44: movsxd eax, dword ptr [rax]
; CHECK-NEXT: 46: add byte ptr [rax], al
; CHECK-NEXT: 48: ret

; SYM:      Name: pubdata
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: .data
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: External
; SYM:      Name: bytes
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: .data
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: Static
; SYM:      Name: there
; SYM-NEXT: Value: 73
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: Label
; SYM:      Name: constant
; SYM-NEXT: Value: 69
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: Static
