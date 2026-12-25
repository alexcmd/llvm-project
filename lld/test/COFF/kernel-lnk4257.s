# REQUIRES: x86
# /KERNEL names every object compiled without cl /kernel, LNK4257 as link.exe
# 14.51 (probed): @feat.00 with 0x80000000 but not 0x40000000. An object that
# does not tell is not named.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj kern.s -o kern.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj asm.s -o asm.obj
# RUN: lld-link /nologo /kernel /entry:main /subsystem:native /nodefaultlib /out:x.exe main.obj kern.obj asm.obj 2>&1 \
# RUN:   | FileCheck %s --implicit-check-not=kern.obj --implicit-check-not=asm.obj
# CHECK: {{^}}main.obj : warning LNK4257: object file was not compiled for kernel mode; the image might not run{{$}}
# RUN: lld-link /nologo /kernel /entry:main /subsystem:native /nodefaultlib /out:x.exe main.obj kern.obj asm.obj /ignore:4257 2>&1 | count 0

#--- main.s
  .globl main
main:
  callq f
  jmp g
.set @feat.00, 0x80000010
#--- kern.s
  .globl f
f:
  ret
.set @feat.00, 0xC0000000
#--- asm.s
  .globl g
g:
  ret
