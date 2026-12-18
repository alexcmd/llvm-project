; .SAFESEH with /safeseh: each handler once in .sxdata (a symbol index of 4
; bytes), the handler a function; the section has no alignment; @feat.00 is
; static and 0x11. Without /safeseh: warning A4024 (on the statement before, so
; once for lines in a row), no .sxdata, @feat.00 0x10.
; As ML.EXE 14.51 writes it.

; RUN: llvm-ml /nologo /c /safeseh /Fo %t.obj %s
; RUN: llvm-readobj --sections --section-data --symbols %t.obj | FileCheck %s
; RUN: llvm-ml /nologo /c /Fo %t2.obj %s 2>&1 | FileCheck %s --check-prefix=WARN --implicit-check-not=warning:
; RUN: llvm-readobj --sections --symbols %t2.obj | FileCheck %s --check-prefix=NOSX

.686p
.model flat, stdcall
extern ehx:proc, ehn:near, ehf:far
hp proto c
; Before the segment and before the PROC: both are fine.
.safeseh h1
.code
h1 proc a:dword
 ret
h1 endp
h2 proc private
 ret
h2 endp
.safeseh h1
.safeseh h2
.safeseh ehx
.safeseh ehn
.safeseh ehf
.safeseh hp
end

; CHECK:      Name: .sxdata
; CHECK:      RawDataSize: 24
; CHECK:      Characteristics [ (0x200)
; CHECK-NEXT:   IMAGE_SCN_LNK_INFO (0x200)
; CHECK-NEXT: ]
; CHECK:      Name: @feat.00
; CHECK-NEXT: Value: 17
; CHECK-NEXT: Section: IMAGE_SYM_ABSOLUTE (-1)
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Null
; CHECK-NEXT: StorageClass: Static
; CHECK:      Name: _h1@4
; CHECK-NEXT: Value: 0
; CHECK-NEXT: Section: .text$mn
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Function
; CHECK-NEXT: StorageClass: External
; CHECK:      Name: _h2@0
; CHECK-NEXT: Value: 7
; CHECK-NEXT: Section: .text$mn
; CHECK-NEXT: BaseType: Null
; CHECK-NEXT: ComplexType: Function
; CHECK-NEXT: StorageClass: Static

; WARN: safeseh.asm:13:1: warning: A4024:directive ignored without /safeseh switch
; WARN: safeseh.asm:24:1: warning: A4024:directive ignored without /safeseh switch

; NOSX-NOT:   .sxdata
; NOSX:       Name: @feat.00
; NOSX-NEXT:  Value: 16
; NOSX-NEXT:  Section: IMAGE_SYM_ABSOLUTE (-1)
; NOSX-NEXT:  BaseType: Null
; NOSX-NEXT:  ComplexType: Null
; NOSX-NEXT:  StorageClass: Static
; NOSX-NOT:   .sxdata
