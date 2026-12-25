; ML-ASSEMBLING: ML64.EXE 14.51 prints " Assembling: <file>" on stdout for each
; source, also with /nologo and for a file that does not exist; not with /quiet.
;
; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s 2>/dev/null | FileCheck %s --check-prefix=LINE --strict-whitespace
; RUN: not llvm-ml64 /nologo /c /Fo %t2.obj %t.nofile.asm 2>/dev/null | FileCheck %s --check-prefix=MISSING
; RUN: llvm-ml64 /nologo /quiet /c /Fo %t.obj %s 2>&1 | count 0
; Not between the output of -filetype=s and of /Fo -.
; RUN: llvm-ml64 /nologo -filetype=s /Fo - %s 2>&1 | FileCheck %s --check-prefix=ASM --implicit-check-not=Assembling:
; RUN: llvm-ml64 /nologo /c /Fo - %s | llvm-readobj --file-headers - | FileCheck %s --check-prefix=OBJ

; LINE: {{^ Assembling: .*assembling_line\.asm$}}
; MISSING: Assembling: {{.*}}.nofile.asm
; ASM: ret
; OBJ: Machine: IMAGE_FILE_MACHINE_AMD64

.code
foo PROC
  ret
foo ENDP
END
