# REQUIRES: x86
## The names of the output files without /OUT (link.exe 14.51, probed): the first
## object given names them, never a library or an unknown option.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc l.s -o l.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc ex.s -o ex.obj
# RUN: llvm-lib /nologo /out:l.lib l.obj
# RUN: llvm-lib /nologo /out:m.lib m.obj
# RUN: rm -rf c1 && mkdir c1 && cp m.obj l.lib c1 && cd c1
# RUN: lld-link /nologo /entry:main /subsystem:console /foo l.lib m.obj | FileCheck --check-prefix=C1 %s
# RUN: ls m.exe
# RUN: not ls l.exe
# RUN: not ls foo.exe
# RUN: cd ..
# C1:      {{^}}LINK : warning LNK4044: unrecognized option '/foo'; ignored{{$}}
# C1-NOT: {{.}}
# RUN: rm -rf c2 && mkdir c2 && cp m.lib c2 && cd c2
# RUN: lld-link /nologo /entry:main /subsystem:console /wholearchive:m.lib | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: rm -rf c3 && mkdir c3 && cp m.lib c3 && cd c3
# RUN: lld-link /nologo /entry:main /subsystem:console /wholearchive m.lib | count 0
# RUN: ls m.exe
# RUN: cd ..

## No object and no /OUT.
# RUN: rm -rf c4 && mkdir c4 && cp m.lib c4 && cd c4
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1159 -- lld-link /nologo /entry:main /subsystem:console /machine:x64 m.lib \
# RUN:   | FileCheck --check-prefix=C4 %s
# RUN: not ls m.exe
# RUN: cd ..
# C4:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# C4-NEXT: {{^}}LINK : fatal error LNK1159: no output file specified{{$}}
# C4-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1159 -- lld-link /nologo /subsystem:console m.lib \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# C5-NEXT: {{^}}LINK : warning LNK4068: /MACHINE not specified; defaulting to X64{{$}}
# C5-NEXT: {{^}}LINK : fatal error LNK1159: no output file specified{{$}}
# C5-NOT: {{.}}
# RUN: rm -rf c6 && mkdir c6 && cp foo.def l.lib c6 && cd c6
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1159 -- lld-link /nologo /dll /noentry /def:foo.def l.lib \
# RUN:   | FileCheck --check-prefix=C6 %s
# RUN: not ls foo.dll
# RUN: not ls foo.lib
# RUN: not ls l.dll
# RUN: cd ..
# C6:      {{^}}LINK : warning LNK4001: no object files specified; libraries used{{$}}
# C6-NEXT: {{^}}LINK : warning LNK4068: /MACHINE not specified; defaulting to X64{{$}}
# C6-NEXT: {{^}}LINK : fatal error LNK1159: no output file specified{{$}}
# C6-NOT: {{.}}

## LIBRARY names the image, and the DLL inside the import library, but not the
## import library, the .exp and the .pdb.
# RUN: rm -rf c7 && mkdir c7 && cp foo.def ex.obj c7 && cd c7
# RUN: lld-link /nologo /dll /noentry /debug /def:foo.def ex.obj | FileCheck --check-prefix=C7 %s
# RUN: ls foo.dll ex.lib ex.exp ex.pdb
# RUN: not ls foo.lib
# RUN: not ls foo.exp
# RUN: not ls foo.pdb
# RUN: cd ..
# C7:      {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C7-NOT: {{.}}
# RUN: llvm-nm -M c7/ex.lib | FileCheck --check-prefix=DLLNAME %s
# DLLNAME: __imp_g1 in foo.dll
# RUN: rm -rf c8 && mkdir c8 && cp foo.def ex.obj c8 && cd c8
# RUN: lld-link /nologo /dll /noentry /noimplib /def:foo.def ex.obj | FileCheck --check-prefix=C8 %s
# RUN: ls foo.dll ex.exp
# RUN: not ls foo.exp
# RUN: cd ..
# C8:      {{^}}   Creating object ex.exp{{$}}
# C8-NOT: {{.}}
# RUN: rm -rf c9 && mkdir c9 && cp foo.def ex.obj c9 && cd c9
# RUN: lld-link /nologo /dll /noentry /def:foo.def /out:zz.dll ex.obj | FileCheck --check-prefix=C9 %s
# RUN: ls zz.dll zz.lib zz.exp
# RUN: cd ..
# C9:      {{^}}   Creating library zz.lib and object zz.exp{{$}}
# C9-NEXT: {{^}}zz.exp : warning LNK4070: /OUT:foo.dll directive in .EXP differs from output filename 'zz.dll'; ignoring directive{{$}}
# C9-NOT: {{.}}
# RUN: rm -rf c10 && mkdir c10 && cp nn.def ex.obj c10 && cd c10
# RUN: lld-link /nologo /dll /noentry /def:nn.def ex.obj | FileCheck --check-prefix=C10 %s
# RUN: ls ex.dll ex.lib ex.exp
# RUN: cd ..
# C10:      {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C10-NOT: {{.}}

## /ENTRY without a subsystem.
# RUN: rm -rf c11 && mkdir c11 && cp l.obj c11 && cd c11
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1221 -- lld-link /nologo /entry:lf l.obj \
# RUN:   | FileCheck --check-prefix=C11 %s
# RUN: not ls l.exe
# RUN: cd ..
# C11:      {{^}}LINK : fatal error LNK1221: a subsystem can't be inferred and must be defined{{$}}
# C11-NOT: {{.}}

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- l.s
.text
.def "lf"; .scl 2; .type 32; .endef
.globl "lf"
"lf":
  ret

#--- ex.s
.text
.def "g1"; .scl 2; .type 32; .endef
.globl "g1"
"g1":
  ret

#--- foo.def
LIBRARY foo
EXPORTS
 g1

#--- nn.def
LIBRARY
EXPORTS
 g1
