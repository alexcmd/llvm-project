; ML-PATHMAP (openrt extension): -fdebug-prefix-map=OLD=NEW and its alias
; /pathmap:OLD=NEW replace a path prefix in every path the object records:
; S_OBJNAME, the cwd/exe/src entries of S_ENVBLOCK and the source file of the
; checksum table. The last matching map wins.
;
; RUN: rm -rf %t && mkdir -p %t/src
; RUN: cp %s %t/src/a.asm
; RUN: cd %t && llvm-ml -m64 /nologo /c /Zi -fdebug-prefix-map=%t=X:/map /pathmap:%ml_tools_dir=X:/tools /Fo %t/src/a.obj %t/src/a.asm 2>&1 | FileCheck %s --check-prefix=MSG --allow-empty
; RUN: llvm-readobj --codeview %t/src/a.obj | FileCheck %s --check-prefix=MAP
; /Zd: only the object name and the checksum table carry paths.
; RUN: cd %t && llvm-ml -m64 /nologo /c /Zd /pathmap:%t=X:/map /Fo %t/src/zd.obj %t/src/a.asm
; RUN: llvm-readobj --codeview %t/src/zd.obj | FileCheck %s --check-prefix=ZD
; A map without '=' is an error.
; RUN: not llvm-ml -m64 /nologo /c -fdebug-prefix-map=nomap /Fo %t/src/bad.obj %t/src/a.asm 2>&1 | FileCheck %s --check-prefix=BAD

; MSG-NOT: A4018

; MAP:      ObjectName: X:/map{{[\\/]}}src{{[\\/]}}a.obj{{$}}
; MAP:      cwd
; MAP-NEXT: X:/map{{$}}
; MAP-NEXT: exe
; MAP-NEXT: X:/tools{{[\\/]}}llvm-ml
; MAP-NEXT: src
; MAP-NEXT: X:/map{{[\\/]}}src{{[\\/]}}a.asm{{$}}
; MAP:      Filename: X:/map{{[\\/]}}src{{[\\/]}}a.asm (0x1)

; ZD:      ObjectName: X:/map{{[\\/]}}src{{[\\/]}}zd.obj{{$}}
; ZD-NOT:  EnvBlockSym
; ZD:      Filename: X:/map{{[\\/]}}src{{[\\/]}}a.asm (0x1)

; BAD: error: invalid argument 'nomap' to -fdebug-prefix-map; expected <old>=<new>

.code
foo PROC
  ret
foo ENDP
END
