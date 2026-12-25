# REQUIRES: x86
## The order link.exe 14.51 takes the inputs in (probed): every object is read
## before a library is searched, so a library in front does not provide a symbol
## that a later object defines.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc b.s -o b.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lf.s -o lf.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: llvm-lib /nologo /out:f.lib lf.obj
# RUN: llvm-lib /nologo /out:m.lib m.obj
# RUN: rm -rf c1 && mkdir c1 && cp a.obj b.obj f.lib c1 && cd c1
# RUN: lld-link /nologo /entry:main /subsystem:console a.obj f.lib b.obj | count 0
# RUN: ls a.exe
# RUN: cd ..
# RUN: rm -rf c2 && mkdir c2 && cp a.obj b.obj f.lib c2 && cd c2
# RUN: lld-link /nologo /entry:main /subsystem:console f.lib a.obj b.obj | count 0
# RUN: ls a.exe
# RUN: not ls f.exe
# RUN: cd ..
# RUN: lld-link /nologo /entry:main /subsystem:console a.obj f.lib /out:x.exe | count 0

## An object given twice is named with backslashes.
# RUN: mkdir -p sub && cp m.obj sub/m.obj
# RUN: lld-link /nologo /entry:main /subsystem:console sub/m.obj sub/m.obj /out:x.exe \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}sub\m.obj : warning LNK4042: object specified more than once; extras ignored{{$}}
# C4-NOT: {{.}}

## /WHOLEARCHIVE of a missing file, or of one that is not a library.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1356 -- lld-link /nologo /entry:main /subsystem:console m.obj /wholearchive:none \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}LINK : fatal error LNK1356: cannot find library `none.lib' specified to be whole archived{{$}}
# C5-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1356 -- lld-link /nologo /entry:main /subsystem:console m.obj /wholearchive:none.lib \
# RUN:   | FileCheck --check-prefix=C6 %s
# C6:      {{^}}LINK : fatal error LNK1356: cannot find library `none.lib' specified to be whole archived{{$}}
# C6-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1356 -- lld-link /nologo /entry:main /subsystem:console m.obj /wholearchive:b.obj \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}LINK : fatal error LNK1356: cannot find library `b.obj' specified to be whole archived{{$}}
# C7-NOT: {{.}}
# RUN: lld-link /nologo /entry:main /subsystem:console /wholearchive:m | count 0

## A member that /INCLUDE takes is no object given.
# RUN: rm -rf c9 && mkdir c9 && cp m.lib c9 && cd c9
# RUN: lld-link /nologo /entry:main /subsystem:console /include:main m.lib /out:x.exe \
# RUN:   | FileCheck --check-prefix=C9 %s
# RUN: ls x.exe
# RUN: cd ..
# C9:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# C9-NEXT: {{^}}LINK : warning LNK4068: /MACHINE not specified; defaulting to X64{{$}}
# C9-NOT: {{.}}

#--- a.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call f
  ret

#--- b.s
.text
.def "f"; .scl 2; .type 32; .endef
.globl "f"
"f":
  ret

#--- lf.s
.text
.def "f"; .scl 2; .type 32; .endef
.globl "f"
"f":
  ret
.def "f2"; .scl 2; .type 32; .endef
.globl "f2"
"f2":
  ret

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret
