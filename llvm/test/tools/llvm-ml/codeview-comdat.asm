; F171: /Gy puts each procedure into a COMDAT section of its own; its lines and
; symbols are in an associative .debug$S section. Sections, lines and symbols
; as ML64.EXE 14.51 writes them for this file.

; RUN: llvm-ml -m64 /nologo /c /Zi /Gy /Fo %t.obj %s
; RUN: llvm-readobj --symbols %t.obj | FileCheck %s --check-prefix=COMDAT
; RUN: llvm-pdbutil dump -l %t.obj | FileCheck %s --check-prefix=LINES
; RUN: llvm-pdbutil dump -symbols %t.obj | FileCheck %s --check-prefix=SYMS
; RUN: llvm-ml -m64 /nologo /c /Zi /Gy /Gy- /Fo %t.no.obj %s
; RUN: llvm-readobj --symbols %t.no.obj | FileCheck %s --check-prefix=NO

EXTERN ext:PROC
.data
dd1 dd 5
.code
f PROC                  ; line 16
  ret
f ENDP
g PROC FRAME            ; line 19
  push rbx
  .pushreg rbx
  .endprolog
  call ext              ; line 23
inl:
  call f                ; line 25
  pop rbx
  ret
pl::
  ret                   ; line 29
g ENDP
s2 SEGMENT READ EXECUTE 'CODE'
k PROC                  ; line 32
  ret
k ENDP
s2 ENDS
  nop                   ; line 36, not in a COMDAT
END

; NO-NOT: Selection: NoDuplicates
; NO-NOT: Selection: Associative

; COMDAT:         Name: .text$mn
; COMDAT:         Length: 1
; COMDAT:         Selection: NoDuplicates (0x1)
; COMDAT:         Name: f
; COMDAT:         Name: .text$mn
; COMDAT:         Length: 14
; COMDAT:         Selection: NoDuplicates (0x1)
; COMDAT:         Name: g
; COMDAT:         Name: s2
; COMDAT:         Length: 1
; COMDAT:         Selection: NoDuplicates (0x1)
; COMDAT:         Name: k
; COMDAT-COUNT-3: Selection: Associative (0x5)

; LINES-DAG: 16 00000000 17 00000000
; LINES-DAG: 19 00000000 20 00000000 23 00000001 25 00000006 26 0000000B 27 0000000C 29 0000000D
; LINES-DAG: 32 00000000 33 00000000
; LINES-DAG: 36 00000000

; SYMS:      S_ENVBLOCK
; SYMS:      S_LDATA32 {{.*}} `dd1`
; SYMS-NEXT: type =
; SYMS:      S_GPROC32 {{.*}} `f`
; SYMS-NEXT: code size = 1
; SYMS-NEXT: type =
; SYMS-NEXT: S_END
; SYMS:      S_GPROC32 {{.*}} `g`
; SYMS-NEXT: code size = 14
; SYMS-NEXT: debug start = 1, debug end = 14
; SYMS-NEXT: S_LABEL32 {{.*}} `inl`
; SYMS-NEXT: flags = none
; SYMS-NEXT: S_END
; SYMS-NEXT: S_LABEL32 {{.*}} `pl`
; SYMS-NEXT: flags = none
; SYMS:      S_GPROC32 {{.*}} `k`
; SYMS-NEXT: code size = 1
