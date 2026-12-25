# REQUIRES: x86
# /DYNAMICDEOPT:SUFFIX=<x> names the second image and its PDB, /DYNAMICDEOPT:SYNC
# is the bare option; /OPT:ICF with either is LNK2057 (link.exe 14.51, probed).

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj a.s -o a.obj
# RUN: lld-link /nologo /entry:main /subsystem:console /nodefaultlib /debug /incremental:no /dynamicdeopt:suffix=.foo \
# RUN:   a.obj /out:x.exe 2>&1 | FileCheck %s --allow-empty --check-prefix=NONE
# NONE-NOT: LNK2057
# RUN: ls x.exe x.pdb x.foo.exe x.foo.pdb
# RUN: not ls x.alt.exe
# RUN: lld-link /nologo /entry:main /subsystem:console /nodefaultlib /debug /incremental:no /dynamicdeopt:sync \
# RUN:   /opt:ref,icf a.obj /out:y.exe 2>&1 | FileCheck %s --check-prefix=ICF
# ICF: LINK : warning LNK2057: '/DYNAMICDEOPT' combined with '/OPT:ICF' has a degraded debugging experience; link without '/OPT:ICF', or with '/DYNAMICDEOPT-ALLOWICF' to disable this warning
# RUN: ls y.exe y.pdb y.alt.exe y.alt.pdb
# RUN: lld-link /nologo /entry:main /subsystem:console /nodefaultlib /debug /incremental:no /dynamicdeopt \
# RUN:   /opt:ref,icf /dynamicdeopt-allowicf a.obj /out:z.exe 2>&1 | FileCheck %s --allow-empty --check-prefix=NONE

#--- a.s
  .globl main
main:
  ret
