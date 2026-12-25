# REQUIRES: x86
## Exports as link.exe 14.51 treats them (probed). The .def file comes first,
## then /EXPORT, wherever they stand on the command line, then the directives.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc ex.s -o ex.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc two.s -o two.obj
# RUN: rm -rf c1 && mkdir c1 && cp q.def ex.obj c1 && cd c1
# RUN: lld-link /nologo /dll /noentry /export:g1,@4 /def:q.def ex.obj | FileCheck --check-prefix=C1 %s
# RUN: ls ex.dll ex.lib ex.exp
# RUN: cd ..
# C1:      {{^}}LINK : warning LNK4197: export 'g1' specified multiple times; using first specification{{$}}
# C1-NEXT: {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C1-NOT: {{.}}
# RUN: llvm-objdump -p c1/ex.dll | FileCheck --check-prefix=TABLE %s
# TABLE:      Ordinal      RVA  Name
# TABLE-NEXT:       7 {{.*}} g2
# TABLE-NEXT:       9 {{.*}} g1

## LNK4197 is named by the place of the repeated one.
# RUN: lld-link /nologo /dll /noentry /noexp /noimplib two.obj | FileCheck --check-prefix=C2 %s
# C2:      {{^}}two.obj : warning LNK4197: export 'h1' specified multiple times; using first specification{{$}}
# C2-NOT: {{.}}
# RUN: lld-link /nologo /dll /noentry /noexp /noimplib /export:g1=g2 ex.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# C3:      {{^}}ex.obj : warning LNK4197: export 'g1' specified multiple times; using first specification{{$}}
# C3-NOT: {{.}}
# RUN: lld-link /nologo /dll /noentry /noexp /noimplib /export:g2 /export:g2,@3 ex.obj \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}LINK : warning LNK4197: export 'g2' specified multiple times; using first specification{{$}}
# C4-NOT: {{.}}

## Two exports with one ordinal: after the library line, no file is left.
# RUN: rm -rf c5 && mkdir c5 && cp r.def ex.obj c5 && cd c5
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1121 -- lld-link /nologo /dll /noentry /def:r.def ex.obj \
# RUN:   | FileCheck --check-prefix=C5 %s
# RUN: not ls ex.dll
# RUN: not ls ex.lib
# RUN: not ls ex.exp
# RUN: cd ..
# C5:      {{^}}r.def : warning LNK4197: export 'g2' specified multiple times; using first specification{{$}}
# C5-NEXT: {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C5-NEXT: {{^}}r.def : fatal error LNK1121: duplicate ordinal number '7'{{$}}
# C5-NOT: {{.}}
# RUN: rm -rf c6 && mkdir c6 && cp ex.obj c6 && cd c6
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1121 -- lld-link /nologo /dll /noentry /export:g2,@5 /export:g3,@5 ex.obj \
# RUN:   | FileCheck --check-prefix=C6 %s
# RUN: not ls ex.dll
# RUN: not ls ex.lib
# RUN: not ls ex.exp
# RUN: cd ..
# C6:      {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C6-NEXT: {{^}}LINK : fatal error LNK1121: duplicate ordinal number '5'{{$}}
# C6-NOT: {{.}}

## An exported entry point, unless under another name.
# RUN: lld-link /nologo /dll /entry:g2 /export:g2 ex.obj | FileCheck --check-prefix=C7 %s
# C7:      {{^}}LINK : warning LNK4216: Exported entry point g2{{$}}
# C7-NEXT: {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C7-NOT: {{.}}
# RUN: lld-link /nologo /dll /entry:g2 /export:x=g2 ex.obj | FileCheck --check-prefix=C8 %s
# C8:      {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C8-NOT: {{.}}

## Unresolved exports, in name order, a repeated one once; /FORCE does not help.
## A decorated C++ name is reported later, after the import library is written.
# RUN: rm -rf c9 && mkdir c9 && cp ex.obj c9 && cd c9
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /dll /noentry /export:zz /export:aa /export:mm,@2 /export:mm ex.obj \
# RUN:   | FileCheck --check-prefix=C9 %s
# RUN: not ls ex.lib
# RUN: cd ..
# C9:      {{^}}LINK : warning LNK4197: export 'mm' specified multiple times; using first specification{{$}}
# C9-NEXT: {{^}}LINK : error LNK2001: unresolved external symbol aa{{$}}
# C9-NEXT: {{^}}LINK : error LNK2001: unresolved external symbol mm{{$}}
# C9-NEXT: {{^}}LINK : error LNK2001: unresolved external symbol zz{{$}}
# C9-NEXT: {{^}}ex.lib : fatal error LNK1120: 3 unresolved externals{{$}}
# C9-NOT: {{.}}
# RUN: rm -rf c10 && mkdir c10 && cp ex.obj c10 && cd c10
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /dll /noentry /force /export:zz ex.obj \
# RUN:   | FileCheck --check-prefix=C10 %s
# RUN: not ls ex.dll
# RUN: not ls ex.lib
# RUN: cd ..
# C10:      {{^}}LINK : error LNK2001: unresolved external symbol zz{{$}}
# C10-NEXT: {{^}}ex.lib : fatal error LNK1120: 1 unresolved externals{{$}}
# C10-NOT: {{.}}
# RUN: rm -rf c11 && mkdir c11 && cp ex.obj c11 && cd c11
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /dll /noentry /export:?g2@@YAHXZ ex.obj \
# RUN:   | FileCheck --check-prefix=C11 %s
# RUN: ls ex.lib ex.exp
# RUN: not ls ex.dll
# RUN: cd ..
# C11:      {{^}}   Creating library ex.lib and object ex.exp{{$}}
# C11-NEXT: {{^}}ex.exp : error LNK2001: unresolved external symbol "int __cdecl g2(void)" (?g2@@YAHXZ){{$}}
# C11-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C11-NEXT: {{^}}    g2{{$}}
# C11-NEXT: {{^}}ex.dll : fatal error LNK1120: 1 unresolved externals{{$}}
# C11-NOT: {{.}}
# RUN: rm -rf c12 && mkdir c12 && cp ex.obj c12 && cd c12
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /dll /noentry /export:?g2@@YAHXZ /export:zz ex.obj \
# RUN:   | FileCheck --check-prefix=C12 %s
# RUN: not ls ex.lib
# RUN: cd ..
# C12:      {{^}}LINK : error LNK2001: unresolved external symbol zz{{$}}
# C12-NEXT: {{^}}ex.lib : fatal error LNK1120: 1 unresolved externals{{$}}
# C12-NOT: {{.}}

#--- ex.s
.text
.def "g1"; .scl 2; .type 32; .endef
.globl "g1"
"g1":
  ret
.def "g2"; .scl 2; .type 32; .endef
.globl "g2"
"g2":
  ret
.def "g3"; .scl 2; .type 32; .endef
.globl "g3"
"g3":
  ret
.section .drectve,"yn"
.ascii " /export:g1"

#--- two.s
.text
.def "h1"; .scl 2; .type 32; .endef
.globl "h1"
"h1":
  ret
.def "h2"; .scl 2; .type 32; .endef
.globl "h2"
"h2":
  ret
.section .drectve,"yn"
.ascii " /export:h1=h2 /export:h1"

#--- q.def
EXPORTS
 g2 @7
 g1 @9

#--- r.def
EXPORTS
 g2 @7
 g2 @8
 g1 @7
