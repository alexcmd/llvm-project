; The sections as ML.EXE (after .MODEL) and ML64.EXE write them: _TEXT
; (.text$mn) and _DATA (.data) always, as sections 1 and 2 whatever the source
; opens first; then the other segments; .debug$S with the alignment 1;
; .drectve last, without an alignment. @feat.00 of ML.EXE is static and 0x10.
; As ML.EXE 14.51 and ML64.EXE 14.51 write them.

; RUN: llvm-ml64 /nologo /c /Fo %t64.obj %s
; RUN: llvm-readobj --sections %t64.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /Fo %t32.obj %s
; RUN: llvm-readobj --sections --symbols %t32.obj | FileCheck %s --check-prefixes=CHECK,X86
; RUN: llvm-ml /nologo /c /Fo %t32b.obj /DNOMODEL %s
; RUN: llvm-readobj --sections %t32b.obj | FileCheck %s --check-prefix=NOMODEL

ifdef NOMODEL
.686p
foo segment
d1 dd 1
foo ends
else
ifndef rax
.686p
.model flat, c
endif
includelib foo.lib
foo segment
d1 dd 1
foo ends
endif
end

; CHECK:      Number: 1
; CHECK-NEXT: Name: .text$mn
; CHECK-NEXT: VirtualSize: 0x0
; CHECK-NEXT: VirtualAddress: 0x0
; CHECK-NEXT: RawDataSize: 0
; CHECK:      Number: 2
; CHECK-NEXT: Name: .data
; CHECK-NEXT: VirtualSize: 0x0
; CHECK-NEXT: VirtualAddress: 0x0
; CHECK-NEXT: RawDataSize: 0
; CHECK:      Number: 3
; CHECK-NEXT: Name: foo
; CHECK:      Number: 4
; CHECK-NEXT: Name: .debug$S
; CHECK:      Characteristics [ (0x42100040)
; CHECK-NEXT:   IMAGE_SCN_ALIGN_1BYTES (0x100000)
; CHECK:      Number: 5
; CHECK-NEXT: Name: .drectve
; CHECK:      Characteristics [ (0xA00)

; X86:      Name: @feat.00
; X86-NEXT: Value: 16
; X86-NEXT: Section: IMAGE_SYM_ABSOLUTE (-1)
; X86-NEXT: BaseType: Null
; X86-NEXT: ComplexType: Null
; X86-NEXT: StorageClass: Static

; NOMODEL-NOT: Name: .text$mn
; NOMODEL-NOT: Name: .data
; NOMODEL:     Name: foo
; NOMODEL-NOT: Name: .text$mn
; NOMODEL-NOT: Name: .data
