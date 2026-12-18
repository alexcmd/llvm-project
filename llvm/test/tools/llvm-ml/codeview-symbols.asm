; F171: /Zi describes the data, the code labels and the structures. The types and
; what is local to a procedure are as ML64.EXE 14.51 writes them for this file;
; its order is another one.

; RUN: llvm-ml -m64 /nologo /c /Zi /Fo %t.obj %s
; RUN: llvm-pdbutil dump -symbols %t.obj | FileCheck %s --check-prefix=SYMS
; RUN: llvm-pdbutil dump -types %t.obj | FileCheck %s --check-prefix=TYPES
; RUN: llvm-ml -m64 /nologo /c /Zi /ml64-encoding /Fo %t.enc.obj %s
; RUN: llvm-readobj --symbols %t.enc.obj | FileCheck %s --check-prefix=CLASS

IN1 STRUCT
 p dw ?
 q dd ?
IN1 ENDS
U1 UNION
 i dd ?
 f real4 ?
U1 ENDS
OUT1 STRUCT 8
 cc db ?
 nn IN1 <>
 arr dw 4 dup(?)
 ppp dq ?
 bb byte 3 dup(?)
OUT1 ENDS
N1 STRUCT
 a dd ?
 STRUCT inner
  b db ?
  c dw ?
 ENDS
 UNION
  d dd ?
  e db ?
 ENDS
 dw ?
 z db ?
N1 ENDS

PUBLIC pubd

.data
b1 db 1
w1 dw 2
d1 dword 5
q1 dq 7
sb1 sbyte -1
sw1 sword -1
sd1 sdword -1
sq1 sqword -1
rr4 real4 1.0
rr8 real8 1.0
rr10 real10 1.0
fw df 0
str1 db "hello",0
arrd dd 10 dup(1)
pubd dd 9
 dd 10
o1 OUT1 <>
oa IN1 3 dup(<>)

.code
before:
  nop
addf PROC
lab:
  add eax, edx
publ::
  nop
@@:
  jmp @B
dcode db 5
addf ENDP
END

; SYMS:      S_LDATA32 {{.*}} `b1`
; SYMS-NEXT: type = 0x0020 (unsigned char)
; SYMS-NEXT: S_LDATA32 {{.*}} `w1`
; SYMS-NEXT: type = 0x0021 (unsigned short)
; SYMS-NEXT: S_LDATA32 {{.*}} `d1`
; SYMS-NEXT: type = 0x0022 (unsigned long)
; SYMS-NEXT: S_LDATA32 {{.*}} `q1`
; SYMS-NEXT: type = 0x0077 (unsigned __int64)
; SYMS-NEXT: S_LDATA32 {{.*}} `sb1`
; SYMS-NEXT: type = 0x0010 (signed char)
; SYMS-NEXT: S_LDATA32 {{.*}} `sw1`
; SYMS-NEXT: type = 0x0011 (short)
; SYMS-NEXT: S_LDATA32 {{.*}} `sd1`
; SYMS-NEXT: type = 0x0012 (long)
; SYMS-NEXT: S_LDATA32 {{.*}} `sq1`
; SYMS-NEXT: type = 0x0076 (__int64)
; SYMS-NEXT: S_LDATA32 {{.*}} `rr4`
; SYMS-NEXT: type = 0x0040 (float)
; SYMS-NEXT: S_LDATA32 {{.*}} `rr8`
; SYMS-NEXT: type = 0x0041 (double)
; SYMS-NEXT: S_LDATA32 {{.*}} `rr10`
; SYMS-NEXT: type = 0x0042 (
; SYMS-NEXT: S_LDATA32 {{.*}} `fw`
; SYMS-NEXT: type = 0x0044 (
; SYMS-NEXT: S_LDATA32 {{.*}} `str1`
; SYMS-NEXT: type = 0x0020 (unsigned char)
; SYMS-NEXT: S_LDATA32 {{.*}} `arrd`
; SYMS-NEXT: type = 0x0022 (unsigned long)
; SYMS-NEXT: S_GDATA32 {{.*}} `pubd`
; SYMS-NEXT: type = 0x0022 (unsigned long)
; SYMS-NEXT: S_LDATA32 {{.*}} `o1`
; SYMS-NEXT: type = 0x1007 (OUT1)
; SYMS-NEXT: S_LDATA32 {{.*}} `oa`
; SYMS-NEXT: type = 0x1003 (IN1)
; SYMS-NEXT: S_LDATA32 {{.*}} `dcode`
; SYMS-NEXT: type = 0x0020 (unsigned char)
; SYMS-NEXT: S_GPROC32 {{.*}} `addf`
; SYMS-NEXT: code size =
; SYMS-NEXT: type = `0x1001 (void ())`
; SYMS-NEXT: S_LABEL32 {{.*}} `lab`
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_END
; SYMS-NEXT: S_LABEL32 {{.*}} `before`
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_LABEL32 {{.*}} `publ`
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_UDT {{.*}} `IN1`
; SYMS-NEXT: original type = 0x1003
; SYMS-NEXT: S_UDT {{.*}} `U1`
; SYMS-NEXT: original type = 0x1005
; SYMS-NEXT: S_UDT {{.*}} `OUT1`
; SYMS-NEXT: original type = 0x1007
; SYMS-NEXT: S_UDT {{.*}} `N1`
; SYMS-NEXT: original type = 0x100B
; SYMS-NOT:  S_

; TYPES:      0x1001 | LF_PROCEDURE
; TYPES:      0x1002 | LF_FIELDLIST [size = 28]
; TYPES-NEXT: - LF_MEMBER [name = `p`, Type = 0x0021 (unsigned short), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `q`, Type = 0x0022 (unsigned long), offset = 2, attrs = public]
; TYPES-NEXT: 0x1003 | LF_STRUCTURE [size = 28] `IN1`
; TYPES-NEXT: vtable: <no type>, base list: <no type>, field list: 0x1002
; TYPES-NEXT: options: packed, sizeof 6
; TYPES-NEXT: 0x1004 | LF_FIELDLIST [size = 28]
; TYPES-NEXT: - LF_MEMBER [name = `i`, Type = 0x0022 (unsigned long), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `f`, Type = 0x0040 (float), offset = 0, attrs = public]
; TYPES-NEXT: 0x1005 | LF_STRUCTURE [size = 28] `U1`
; TYPES-NEXT: field list: 0x1004
; TYPES-NEXT: options: packed, sizeof 4
; TYPES-NEXT: 0x1006 | LF_FIELDLIST [size = 84]
; TYPES-NEXT: - LF_MEMBER [name = `cc`, Type = 0x0020 (unsigned char), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `nn`, Type = 0x1003, offset = 4, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `arr`, Type = 0x0021 (unsigned short), offset = 10, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `ppp`, Type = 0x0077 (unsigned __int64), offset = 24, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `bb`, Type = 0x0020 (unsigned char), offset = 32, attrs = public]
; TYPES-NEXT: 0x1007 | LF_STRUCTURE [size = 28] `OUT1`
; TYPES-NEXT: field list: 0x1006
; TYPES-NEXT: options: packed, sizeof 40
; TYPES-NEXT: 0x1008 | LF_FIELDLIST
; TYPES-NEXT: - LF_MEMBER [name = `b`, Type = 0x0020 (unsigned char), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `c`, Type = 0x0021 (unsigned short), offset = 1, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `d`, Type = 0x0022 (unsigned long), offset = 7, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `e`, Type = 0x0020 (unsigned char), offset = 7, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `z`, Type = 0x0020 (unsigned char), offset = 13, attrs = public]
; TYPES-NEXT: 0x1009 | LF_STRUCTURE [size = 28] `inner`
; TYPES-NEXT: field list: 0x1008
; TYPES-NEXT: options: packed, sizeof 3
; TYPES-NEXT: 0x100A | LF_FIELDLIST
; TYPES-NEXT: - LF_MEMBER [name = `a`, Type = 0x0022 (unsigned long), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `inner`, Type = 0x1009, offset = 4, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `b`, Type = 0x0020 (unsigned char), offset = 0, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `c`, Type = 0x0021 (unsigned short), offset = 1, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `d`, Type = 0x0022 (unsigned long), offset = 7, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `e`, Type = 0x0020 (unsigned char), offset = 7, attrs = public]
; TYPES-NEXT: - LF_MEMBER [name = `z`, Type = 0x0020 (unsigned char), offset = 13, attrs = public]
; TYPES-NEXT: 0x100B | LF_STRUCTURE [size = 28] `N1`
; TYPES-NEXT: field list: 0x100A
; TYPES-NEXT: options: packed, sizeof 14

; CLASS:      Name: lab
; CLASS-NEXT: Value: 1
; CLASS-NEXT: Section: .text
; CLASS-NEXT: BaseType: Null
; CLASS-NEXT: ComplexType: Null
; CLASS-NEXT: StorageClass: Label
