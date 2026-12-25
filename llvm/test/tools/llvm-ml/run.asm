; RUN: llvm-ml --help | FileCheck %s
; RUN: llvm-ml | FileCheck %s
; RUN: not llvm-ml /nologo /quiet | FileCheck %s --check-prefix=NOFILE

; CHECK: USAGE: llvm-ml
; NOFILE: MASM : fatal error A1017:missing source filename
