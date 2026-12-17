; /Zi: the types and symbols of LABEL, TYPEDEF, RECORD, LOCAL and parameters.
; Values: ML64.EXE 14.51, in another order.

; RUN: llvm-ml64 /nologo /c /Zi /Fo %t.obj %s
; RUN: llvm-pdbutil dump -symbols %t.obj | FileCheck %s --check-prefix=SYMS
; RUN: llvm-pdbutil dump -types %t.obj | FileCheck %s --check-prefix=TYPES

R1 RECORD hi:3, lo:9
S1 STRUCT
 a dword ?
 r R1 <>
S1 ENDS
COUNT TYPEDEF dword
T1 TYPEDEF S1
PB TYPEDEF ptr byte
PV TYPEDEF ptr
PS TYPEDEF ptr S1
PSW TYPEDEF ptr sword

PUBLIC gdat
.data
ldat LABEL word
gdat LABEL S1
v1 COUNT 1
v2 T1 <>
v3 PS 0
v4 R1 <1,2>

.code
f PROC USES rbx, p1:dword, p2:ptr byte, p3:ptr S1
 LOCAL x:COUNT, y[4]:byte, z:R1
 mov x, 1
inner:
 ret
outer LABEL near
global::
f ENDP

END

; SYMS:      S_LDATA32 {{.*}} `ldat`
; SYMS-NEXT: type = 0x0021 (unsigned short), addr = 0000:0000
; SYMS-NEXT: S_GDATA32 {{.*}} `gdat`
; SYMS-NEXT: type = 0x1005 (S1), addr = 0000:0000
; SYMS-NEXT: S_LDATA32 {{.*}} `v1`
; SYMS-NEXT: type = 0x0022 (unsigned long), addr = 0000:0000
; SYMS-NEXT: S_LDATA32 {{.*}} `v2`
; SYMS-NEXT: type = 0x1005 (S1), addr = 0000:0000
; SYMS-NEXT: S_LDATA32 {{.*}} `v3`
; SYMS-NEXT: type = 0x1006 (S1*), addr = 0000:0000
; SYMS-NEXT: S_LDATA32 {{.*}} `v4`
; SYMS-NEXT: type = 0x1003 (R1), addr = 0000:0000
; SYMS-NEXT: S_GPROC32 {{.*}} `f`
; SYMS-NEXT: addr = 0000:0000, code size = 19
; SYMS-NEXT: type = `0x1008 (void (unsigned long, unsigned ch...)`, debug start = 9, debug end = 19, flags = none
; SYMS-NEXT: S_REGREL32 {{.*}} `p1`
; SYMS-NEXT: type = 0x0022 (unsigned long), register = RBP, offset = 16
; SYMS-NEXT: S_REGREL32 {{.*}} `p2`
; SYMS-NEXT: type = 0x0620 (unsigned char*), register = RBP, offset = 24
; SYMS-NEXT: S_REGREL32 {{.*}} `p3`
; SYMS-NEXT: type = 0x1006 (S1*), register = RBP, offset = 32
; SYMS-NEXT: S_REGREL32 {{.*}} `x`
; SYMS-NEXT: type = 0x0022 (unsigned long), register = RBP, offset = 4294967292
; SYMS-NEXT: S_REGREL32 {{.*}} `y`
; SYMS-NEXT: type = 0x0020 (unsigned char), register = RBP, offset = 4294967288
; SYMS-NEXT: S_REGREL32 {{.*}} `z`
; SYMS-NEXT: type = 0x1003 (R1), register = RBP, offset = 4294967286
; SYMS-NEXT: S_LABEL32 {{.*}} `inner` (addr = 0000:0000)
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_END {{.*}}
; SYMS-NEXT: S_LABEL32 {{.*}} `outer` (addr = 0000:0000)
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_LABEL32 {{.*}} `global` (addr = 0000:0000)
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_UDT {{.*}} `R1`
; SYMS-NEXT: original type = 0x1003
; SYMS-NEXT: S_UDT {{.*}} `S1`
; SYMS-NEXT: original type = 0x1005
; SYMS-NEXT: S_UDT {{.*}} `COUNT`
; SYMS-NEXT: original type = 0x0022 (unsigned long)
; SYMS-NEXT: S_UDT {{.*}} `T1`
; SYMS-NEXT: original type = 0x1005
; SYMS-NEXT: S_UDT {{.*}} `PB`
; SYMS-NEXT: original type = 0x0620 (unsigned char*)
; SYMS-NEXT: S_UDT {{.*}} `PS`
; SYMS-NEXT: original type = 0x1006
; SYMS-NEXT: S_UDT {{.*}} `PSW`
; SYMS-NEXT: original type = 0x0611 (short*)
; SYMS-NOT:  S_

; TYPES:      0x1000 | LF_BITFIELD
; TYPES-NEXT: type = 0x0021 (unsigned short), bit offset = 9, # bits = 3
; TYPES-NEXT: 0x1001 | LF_BITFIELD
; TYPES-NEXT: type = 0x0021 (unsigned short), bit offset = 0, # bits = 9
; TYPES-NEXT: 0x1002 | LF_FIELDLIST
; TYPES-NEXT: - LF_MEMBER [name = `hi`, Type = 0x1000, offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `lo`, Type = 0x1001, offset = 0, attrs = public]
; TYPES-NEXT: 0x1003 | LF_STRUCTURE {{.*}} `R1`
; TYPES-NEXT: vtable: <no type>, base list: <no type>, field list: 0x1002
; TYPES-NEXT: options: packed, sizeof 2
; TYPES-NEXT: 0x1004 | LF_FIELDLIST
; TYPES-NEXT: - LF_MEMBER [name = `a`, Type = 0x0022 (unsigned long), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `r`, Type = 0x1003, offset = 4, attrs = public]
; TYPES-NEXT: 0x1005 | LF_STRUCTURE {{.*}} `S1`
; TYPES-NEXT: vtable: <no type>, base list: <no type>, field list: 0x1004
; TYPES-NEXT: options: packed, sizeof 6
; TYPES-NEXT: 0x1006 | LF_POINTER
; TYPES-NEXT: referent = 0x1005, mode = pointer, opts = None, kind = ptr64
; TYPES-NEXT: 0x1007 | LF_ARGLIST
; TYPES-NEXT: 0x0022 (unsigned long): `unsigned long`
; TYPES-NEXT: 0x0620 (unsigned char*): `unsigned char*`
; TYPES-NEXT: 0x1006: `S1*`
; TYPES-NEXT: 0x1008 | LF_PROCEDURE
; TYPES-NEXT: return type = 0x0003 (void), # args = 3, param list = 0x1007
; TYPES-NEXT: calling conv = cdecl, options = None
; TYPES-NEXT: 0x1009 | LF_LABEL {{.*}} type = near
