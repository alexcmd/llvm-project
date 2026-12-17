; /Zi on 32-bit x86: S_BPREL32, the calling conventions, near and far.
; Values: ML.EXE 14.51, in another order.

; RUN: llvm-ml /nologo /c /Zi /Fo %t.obj %s
; RUN: llvm-pdbutil dump -symbols %t.obj | FileCheck %s --check-prefix=SYMS
; RUN: llvm-pdbutil dump -types %t.obj | FileCheck %s --check-prefix=TYPES

.686
.model flat, c
PB TYPEDEF ptr byte
PF TYPEDEF far ptr byte

.data
v1 PB 0
v2 PF 0

.code
f PROC p1:dword, p2:PB
 LOCAL x:word
 mov eax, p1
 ret
f ENDP
g PROC FAR stdcall PRIVATE p1:dword
 ret
g ENDP
h PROC pascal p1:byte, p2:dword
 ret
h ENDP
farlab LABEL far
 nop
END

; SYMS:      S_LDATA32 {{.*}} `v1`
; SYMS-NEXT: type = 0x1000 (unsigned char*), addr = 0000:0000
; SYMS-NEXT: S_LDATA32 {{.*}} `v2`
; SYMS-NEXT: type = 0x1008 (unsigned char*), addr = 0000:0000
; SYMS-NEXT: S_GPROC32 {{.*}} `f`
; SYMS-NEXT: addr = 0000:0000, code size = 11
; SYMS-NEXT: type = `0x1002 (void (unsigned long, unsigned ch...)`, debug start = 6, debug end = 11, flags = none
; SYMS-NEXT: S_BPREL32 {{.*}} `p1`
; SYMS-NEXT: type = 0x0022 (unsigned long), offset = 8
; SYMS-NEXT: S_BPREL32 {{.*}} `p2`
; SYMS-NEXT: type = 0x1000 (unsigned char*), offset = 12
; SYMS-NEXT: S_BPREL32 {{.*}} `x`
; SYMS-NEXT: type = 0x0021 (unsigned short), offset = -2
; SYMS-NEXT: S_END {{.*}}
; SYMS-NEXT: S_LPROC32 {{.*}} `g`
; SYMS-NEXT: addr = 0000:0000, code size = 7
; SYMS-NEXT: type = `0x1004 (void (unsigned long))`, debug start = 3, debug end = 7, flags = has fret
; SYMS-NEXT: S_BPREL32 {{.*}} `p1`
; SYMS-NEXT: type = 0x0022 (unsigned long), offset = 12
; SYMS-NEXT: S_END {{.*}}
; SYMS-NEXT: S_GPROC32 {{.*}} `h`
; SYMS-NEXT: addr = 0000:0000, code size = 7
; SYMS-NEXT: type = `0x1006 (void (unsigned char, unsigned lo...)`, debug start = 3, debug end = 7, flags = none
; SYMS-NEXT: S_BPREL32 {{.*}} `p1`
; SYMS-NEXT: type = 0x0020 (unsigned char), offset = 12
; SYMS-NEXT: S_BPREL32 {{.*}} `p2`
; SYMS-NEXT: type = 0x0022 (unsigned long), offset = 8
; SYMS-NEXT: S_END {{.*}}
; SYMS-NEXT: S_LABEL32 {{.*}} `farlab` (addr = 0000:0000)
; SYMS-NEXT: flags = has fret
; SYMS-NEXT: S_UDT {{.*}} `PB`
; SYMS-NEXT: original type = 0x1000
; SYMS-NEXT: S_UDT {{.*}} `PF`
; SYMS-NEXT: original type = 0x1008
; SYMS-NOT:  S_

; TYPES:      0x1000 | LF_POINTER
; TYPES-NEXT: referent = 0x0020 (unsigned char), mode = pointer, opts = None, kind = ptr32
; TYPES-NEXT: 0x1001 | LF_ARGLIST
; TYPES-NEXT: 0x0022 (unsigned long): `unsigned long`
; TYPES-NEXT: 0x1000: `unsigned char*`
; TYPES-NEXT: 0x1002 | LF_PROCEDURE
; TYPES-NEXT: return type = 0x0003 (void), # args = 2, param list = 0x1001
; TYPES-NEXT: calling conv = cdecl, options = None
; TYPES-NEXT: 0x1003 | LF_ARGLIST
; TYPES-NEXT: 0x0022 (unsigned long): `unsigned long`
; TYPES-NEXT: 0x1004 | LF_PROCEDURE
; TYPES-NEXT: return type = 0x0003 (void), # args = 1, param list = 0x1003
; TYPES-NEXT: calling conv = far stdcall, options = None
; TYPES-NEXT: 0x1005 | LF_ARGLIST
; TYPES-NEXT: 0x0020 (unsigned char): `unsigned char`
; TYPES-NEXT: 0x0022 (unsigned long): `unsigned long`
; TYPES-NEXT: 0x1006 | LF_PROCEDURE
; TYPES-NEXT: return type = 0x0003 (void), # args = 2, param list = 0x1005
; TYPES-NEXT: calling conv = pascal, options = None
; TYPES-NEXT: 0x1007 | LF_LABEL {{.*}} type = far
; TYPES-NEXT: 0x1008 | LF_POINTER
; TYPES-NEXT: referent = 0x0020 (unsigned char), mode = pointer, opts = None, kind = far ptr32
