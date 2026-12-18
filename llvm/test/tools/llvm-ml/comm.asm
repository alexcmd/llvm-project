; COMM in MASM syntax: [language] [NEAR] name:type[:count]. A communal
; variable is an external symbol whose value is its size, as ML64.EXE 14.51 and
; ML.EXE 14.51 write it.

; RUN: llvm-ml64 /nologo /c /Fo %t64.obj %s
; RUN: llvm-readobj --symbols %t64.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /Fo %t32.obj %s
; RUN: llvm-readobj --symbols %t32.obj | FileCheck %s --check-prefixes=CHECK,CHECK32

ifndef rax
.686
.model flat, c
endif
S1 struct
 a dd ?
 b db ?
S1 ends
comm f1:dword
comm f4:byte:10, f5:qword
comm f6:5
comm f9:S1:2
.data
x dd 1
comm f15:real8, f16:tbyte:2
ifndef rax
comm near f2:dword:4
endif
.code
 mov eax, f1
 mov al, f4
end

; CHECK:      Name: {{_?}}f1{{$}}
; CHECK-NEXT: Value: 4{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f4{{$}}
; CHECK-NEXT: Value: 10{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f5{{$}}
; CHECK-NEXT: Value: 8{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f6{{$}}
; CHECK-NEXT: Value: 5{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f9{{$}}
; CHECK-NEXT: Value: 10{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f15{{$}}
; CHECK-NEXT: Value: 8{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: {{_?}}f16{{$}}
; CHECK-NEXT: Value: 20{{$}}
; CHECK-NEXT: Section: IMAGE_SYM_UNDEFINED (0)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: External
; CHECK32:    Name: _f2
; CHECK32-NEXT: Value: 16
