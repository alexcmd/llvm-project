# REQUIRES: x86
# /ENCLAVE (link.exe 14.51, probed): the linker fills in the imports of
# __enclave_config (NumberOfImports at 12, ImportList at 16, ImportEntrySize at
# 20), of an object or of its own.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj cfg.s -o cfg.obj
# RUN: lld-link /nologo /enclave /entry:main /subsystem:console /nodefaultlib /incremental:no /out:x.exe \
# RUN:   main.obj cfg.obj %p/Inputs/std64.lib 2>&1 | count 0
# RUN: llvm-objdump -s -j .encl x.exe | FileCheck %s
# CHECK: 50000000 44332211 00000000 01000000
# CHECK-NEXT: {{[0-9a-f]+}} {{[0-9a-f][1-9a-f][0-9a-f]+}} 50000000 00000000

# No __enclave_config: the reference (.ref) is to the linker's, not to 0.
# RUN: lld-link /nologo /enclave /entry:main /subsystem:console /nodefaultlib /incremental:no /out:y.exe \
# RUN:   main.obj %p/Inputs/std64.lib 2>&1 | count 0
# RUN: llvm-objdump -s -j .ref y.exe | FileCheck %s --check-prefix=OWN
# OWN: Contents of section .ref:
# OWN-NEXT: {{[0-9a-f]+}} {{[0-9a-f]+}}40 01000000

#--- main.s
  .globl main
main:
  callq *__imp_ExitProcess(%rip)
  ret
  .section .ref,"dw"
  .quad __enclave_config
#--- cfg.s
  .section .encl,"dw"
  .globl __enclave_config
  .p2align 3
__enclave_config:
  .long 0x50
  .long 0x11223344
  .fill 18, 4, 0
