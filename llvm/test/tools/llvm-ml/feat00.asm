; ML.EXE: static, 0x10 (0x11 with /safeseh).
; RUN: llvm-ml %s /Fo - | llvm-readobj --syms - | FileCheck %s --check-prefix=CHECK-OBJ32 --check-prefix=CHECK-OBJ32-NOSAFESEH
; RUN: llvm-ml64 %s /Fo - | llvm-readobj --syms - | FileCheck %s --check-prefix=CHECK-OBJ --check-prefix=CHECK-OBJ-NOSAFESEH

; RUN: llvm-ml -safeseh %s /Fo - | llvm-readobj --syms - | FileCheck %s --check-prefix=CHECK-OBJ32 --check-prefix=CHECK-OBJ32-SAFESEH
; RUN: llvm-ml64 -safeseh /c %s /Fo %t.obj 2>&1 | FileCheck %s --check-prefix=CHECK-SAFESEH64 --allow-empty
; RUN: llvm-readobj --syms %t.obj | FileCheck %s --check-prefix=CHECK-OBJ --check-prefix=CHECK-OBJ-NOSAFESEH

; ML64.EXE takes /safeseh without a word.
; CHECK-SAFESEH64-NOT: warning

.code
noop:
  ret
end

; CHECK-OBJ:       Symbol {
; CHECK-OBJ:         Name: @feat.00
; CHECK-OBJ-NOSAFESEH:  Value: 2
; CHECK-OBJ-NEXT:    Section: IMAGE_SYM_ABSOLUTE
; CHECK-OBJ-NEXT:    BaseType: Null
; CHECK-OBJ-NEXT:    ComplexType: Null
; CHECK-OBJ-NEXT:    StorageClass: External
; CHECK-OBJ-NEXT:    AuxSymbolCount: 0
; CHECK-OBJ-NEXT:  }

; CHECK-OBJ32:       Symbol {
; CHECK-OBJ32:         Name: @feat.00
; CHECK-OBJ32-NOSAFESEH:  Value: 16
; CHECK-OBJ32-SAFESEH:    Value: 17
; CHECK-OBJ32-NEXT:    Section: IMAGE_SYM_ABSOLUTE
; CHECK-OBJ32-NEXT:    BaseType: Null
; CHECK-OBJ32-NEXT:    ComplexType: Null
; CHECK-OBJ32-NEXT:    StorageClass: Static
; CHECK-OBJ32-NEXT:    AuxSymbolCount: 0
; CHECK-OBJ32-NEXT:  }
