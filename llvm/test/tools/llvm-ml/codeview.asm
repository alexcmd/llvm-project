; F171: /Zi writes CodeView line numbers and procedures, /Zd only the lines.
; The line tables are those of ML64.EXE 14.51 for this file, except that each
; starts at the section's first line entry.

; RUN: llvm-ml -m64 /nologo /c /Zi /I %S/Inputs /Fo %t.obj %s 2>&1 | FileCheck %s --check-prefix=MSG --allow-empty
; RUN: llvm-pdbutil dump -l %t.obj | FileCheck %s --check-prefix=LINES
; RUN: llvm-pdbutil dump -symbols -types %t.obj | FileCheck %s --check-prefix=ZI
; RUN: llvm-ml -m64 /nologo /c /Zd /I %S/Inputs /Fo %t.zd.obj %s 2>&1 | FileCheck %s --check-prefix=MSG --allow-empty
; RUN: llvm-pdbutil dump -l %t.zd.obj | FileCheck %s --check-prefix=LINES
; RUN: llvm-pdbutil dump -symbols -types %t.zd.obj | FileCheck %s --check-prefix=ZD
; RUN: llvm-ml -m64 /nologo /c /I %S/Inputs /Fo %t.no.obj %s
; RUN: llvm-pdbutil dump -symbols -types %t.no.obj | FileCheck %s --check-prefix=NONE
; RUN: llvm-readobj --sections --codeview %t.no.obj | FileCheck %s --check-prefix=NONE-SECT

; MSG-NOT: warning

; Without /Zi and /Zd ML64.EXE writes only the names of the object and of the
; assembler.
; NONE-NOT: LF_
; NONE:     S_OBJNAME {{.*}}.no.obj`
; NONE:     S_COMPILE3
; NONE:     flags = no dbg info
; NONE-NOT: S_
; NONE-SECT-NOT: .debug$T
; NONE-SECT:     Name: .debug$S
; NONE-SECT-NOT: .debug$T
; NONE-SECT-NOT: SubSectionType: Lines
; NONE-SECT-NOT: SubSectionType: FileChecksums

EXTERN ext:PROC
two MACRO r
  inc r
  dec r
ENDM

.data
val dd 5


.code
addf PROC                    ; line 41
  two eax                    ; line 42: both instructions
  REPT 2
  nop
  ENDM                       ; line 45: both instructions
lab:
  add eax, edx               ; line 47
  ret
addf ENDP
include codeview.inc
fr PROC FRAME                ; line 51
  push rbx
  .pushreg rbx
  sub rsp, 20h
  .allocstack 20h
  .endprolog
  call ext                   ; line 57
  add rsp, 20h
  pop rbx
  ret
fr ENDP

seg2 SEGMENT READ EXECUTE ALIGN(16) 'CODE'
s2f PROC                     ; line 64
  xor eax, eax
  ret
s2f ENDP
seg2 ENDS
END

; LINES: codeview.asm (SHA-256:
; LINES-NEXT: 0000:00000000-0000001B, line/addr entries = 5
; LINES-NEXT: 41 00000000 42 00000000 45 00000004 47 00000006 48 00000008
; LINES: codeview.inc (SHA-256:
; LINES-NEXT: 0000:00000000-0000001B, line/addr entries = 3
; LINES-NEXT: 1 00000009 2 00000009 3 0000000A
; LINES: codeview.asm (SHA-256:
; LINES-NEXT: 0000:00000000-0000001B, line/addr entries = 7
; LINES-NEXT: 51 0000000B 52 0000000B 54 0000000C 57 00000010 58 00000015 59 00000019 60 0000001A
; LINES: 0000:00000000-00000003, line/addr entries = 3
; LINES-NEXT: 64 00000000 65 00000000 66 00000002

; ZI:      0x1001 | LF_PROCEDURE
; ZI-NEXT: return type = 0x0003 (void), # args = 0, param list = 0x1000
; ZI:      S_OBJNAME {{.*}}.obj`
; ZI:      S_COMPILE3
; ZI-NEXT: machine = intel x86-x64, Ver = LLVM MASM Assembler version {{.*}}, language = masm
; ZI:      flags = none
; ZI-NEXT: S_ENVBLOCK
; ZI-NEXT: - cwd
; ZI-NEXT: - {{.+}}
; ZI-NEXT: - exe
; ZI-NEXT: - {{.*}}llvm-ml
; ZI-NEXT: - src
; ZI-NEXT: - {{.*}}codeview.asm
; ZI-NEXT: S_LDATA32 {{.*}} `val`
; ZI-NEXT: type = 0x0022 (unsigned long)
; ZI:      S_GPROC32 {{.*}} `addf`
; ZI-NEXT: code size = 9
; ZI-NEXT: type = `0x1001 (void ())`, debug start = 0, debug end = 9, flags = none
; ZI-NEXT: S_LABEL32 {{.*}} `lab`
; ZI-NEXT: flags = none
; ZI-NEXT: S_END
; ZI-NEXT: S_GPROC32 {{.*}} `incf`
; ZI-NEXT: code size = 2
; ZI:      S_GPROC32 {{.*}} `fr`
; ZI-NEXT: code size = 16
; ZI-NEXT: debug start = 5, debug end = 16
; ZI:      S_GPROC32 {{.*}} `s2f`
; ZI-NEXT: code size = 3

; ZD-NOT: LF_PROCEDURE
; ZD:     S_COMPILE3
; ZD:     flags = no dbg info
; ZD-NOT: S_ENVBLOCK
; ZD-NOT: S_LDATA32
; ZD-NOT: S_GPROC32
; ZD-NOT: S_LABEL32
