; /Zi: a TYPEDEF PTR to a structure defined later, which has a field of that
; type. ML64.EXE 14.51 writes one pointer, to the structure's (later) record.

; RUN: llvm-ml64 /nologo /c /Zi /Fo %t.obj %s
; RUN: llvm-pdbutil dump -types %t.obj | FileCheck %s

; CHECK:      0x1000 | LF_POINTER
; CHECK-NEXT:          referent = 0x1002, mode = pointer, opts = None, kind = ptr64
; CHECK-NEXT: 0x1001 | LF_FIELDLIST
; CHECK-NEXT:          - LF_MEMBER [name = `next`, Type = 0x1000, offset = 0, attrs = public]
; CHECK-NEXT:          - LF_MEMBER [name = `v`, Type = 0x0022 (unsigned long), offset = 8, attrs = public]
; CHECK-NEXT: 0x1002 | LF_STRUCTURE [size = 28] `Node`
; CHECK-NOT:  forward ref

PN typedef ptr Node
Node struct
 next PN ?
 v dd ?
Node ends
.data
n1 Node <0,5>
end
