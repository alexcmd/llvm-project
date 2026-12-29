; ML-ASSEMBLING: ML64.EXE 14.51 prints " Assembling: <file>" on stdout for each
; source, also with /nologo and /Zs and for a file that does not exist; not with
; /quiet or /EP.
;
; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s 2>/dev/null | FileCheck %s --check-prefix=LINE --strict-whitespace
; RUN: llvm-ml64 /nologo /Zs %s 2>/dev/null | FileCheck %s --check-prefix=LINE --strict-whitespace
; RUN: llvm-ml64 /nologo /c /Fo %t2.obj %s /Fo %t3.obj %s | FileCheck %s --check-prefixes=LINE,TWO --strict-whitespace
; RUN: not llvm-ml64 /nologo /c /Fo %t2.obj %t.nofile.asm 2>/dev/null | FileCheck %s --check-prefix=MISSING
; RUN: llvm-ml64 /nologo /quiet /c /Fo %t.obj %s 2>&1 | count 0
; RUN: llvm-ml64 /nologo /EP %s 2>&1 | FileCheck %s --check-prefix=EP --implicit-check-not="{{^}} Assembling:"
; Not between the output of -filetype=s and of /Fo -.
; RUN: llvm-ml64 /nologo -filetype=s /Fo - %s 2>&1 | FileCheck %s --check-prefix=EP --implicit-check-not="{{^}} Assembling:"
; RUN: llvm-ml64 /nologo /c /Fo - %s | llvm-readobj --file-headers - | FileCheck %s --check-prefix=OBJ

; LINE: {{^ Assembling: .*assembling_line\.asm$}}
; TWO:  {{^ Assembling: .*assembling_line\.asm$}}
; MISSING: Assembling: {{.*}}.nofile.asm
; MISSING: A1000
; EP: {{^[ 	]+ret}}
; OBJ: Machine: IMAGE_FILE_MACHINE_AMD64

.code
foo PROC
  ret
foo ENDP
END
