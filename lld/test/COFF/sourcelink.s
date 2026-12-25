# REQUIRES: x86
## link.exe 14.51 (probed): /SOURCELINK puts the bytes of each file, JSON or not,
## into a PDB stream sourcelink$1, sourcelink$2, ... and adds an empty one.
# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj

# RUN: lld-link /entry:f /subsystem:console /debug a.obj /out:a.exe /sourcelink:one.json /SOURCELINK:two.txt
# RUN: llvm-pdbutil dump -streams a.pdb | FileCheck %s
# CHECK-DAG: Named Stream "sourcelink$1"
# CHECK-DAG: Named Stream "sourcelink$2"
# CHECK-DAG: Named Stream "sourcelink$3"
# CHECK-NOT: sourcelink$4
# RUN: llvm-pdbutil export -stream='sourcelink$1' -out=one.out a.pdb
# RUN: cmp one.json one.out
# RUN: llvm-pdbutil export -stream='sourcelink$2' -out=two.out a.pdb
# RUN: cmp two.txt two.out

## No stream without the option; no file is read without a PDB.
# RUN: lld-link /entry:f /subsystem:console /debug a.obj /out:b.exe
# RUN: llvm-pdbutil dump -streams b.pdb | FileCheck --check-prefix=NONE %s
# NONE-NOT: sourcelink
# RUN: lld-link /entry:f /subsystem:console a.obj /out:c.exe /sourcelink:missing.json

# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1104 -- lld-link /entry:f /subsystem:console /debug a.obj /out:d.exe /sourcelink:missing.json \
# RUN:   | FileCheck --check-prefix=MISSING %s
# MISSING: LINK : fatal error LNK1104: cannot open file 'missing.json'
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1136 -- lld-link /entry:f /subsystem:console /debug a.obj /out:d.exe /sourcelink:empty.json \
# RUN:   | FileCheck --check-prefix=EMPTY %s
# EMPTY: empty.json : fatal error LNK1136: invalid or corrupt file

#--- one.json
{"documents":{"C:\\src\\*":"https://example.com/*"}}
#--- two.txt
x
#--- empty.json
#--- a.s
.globl f
f:
  ret
