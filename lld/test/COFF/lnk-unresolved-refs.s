# REQUIRES: x86
## Which reference of an unresolved symbol link.exe 14.51 shows (probed): the
## first one in the object's own section order, .data and .debug$S and COMDAT
## sections among them. Inside a function it is LNK2019, else LNK2001, also if a
## later reference is inside a function.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc d.s -o d.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console d.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# C1:      {{^}}d.obj : error LNK2001: unresolved external symbol foo{{$}}
# C1-NEXT: {{^}}d.obj : error LNK2019: unresolved external symbol bar referenced in function main{{$}}
# C1-NEXT: {{^}}d.exe : fatal error LNK1120: 2 unresolved externals{{$}}
# C1-NOT: {{.}}

## An unresolved name of the global scope is followed by every defined symbol of
## the same source name: of any scope, C or C++, whatever the calling convention;
## for a root symbol too. A member or namespace name has no hint.
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc h.s -o h.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc h2.s -o h2.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console h.obj h2.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# C2:      {{^}}h.obj : error LNK2019: unresolved external symbol "int __cdecl fh(int)" (?fh@@YAHH@Z) referenced in function main{{$}}
# C2-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C2-NEXT: {{^}}    "int __cdecl fh(char)" (?fh@@YAHD@Z){{$}}
# C2-NEXT: {{^}}    "public: void __cdecl S::fh(void)" (?fh@S@@QEAAXXZ){{$}}
# C2-NEXT: {{^}}    fh{{$}}
# C2-NEXT: {{^}}    fh@@8{{$}}
# C2-NEXT: {{^}}h.obj : error LNK2019: unresolved external symbol fc referenced in function main{{$}}
# C2-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C2-NEXT: {{^}}    "int __cdecl fc(void)" (?fc@@YAHXZ){{$}}
# C2-NEXT: {{^}}h.obj : error LNK2019: unresolved external symbol "__declspec(dllimport) int __cdecl fh(int)" (__imp_?fh@@YAHH@Z) referenced in function main{{$}}
# C2-NEXT: {{^}}h.obj : error LNK2019: unresolved external symbol "public: void __cdecl S::fd(void)" (?fd@S@@QEAAXXZ) referenced in function main{{$}}
# C2-NEXT: {{^}}h.exe : fatal error LNK1120: 4 unresolved externals{{$}}
# C2-NOT: {{.}}
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console /include:fc m.obj h2.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# C3:      {{^}}LINK : error LNK2001: unresolved external symbol fc{{$}}
# C3-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C3-NEXT: {{^}}    "int __cdecl fc(void)" (?fc@@YAHXZ){{$}}
# C3-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C3-NOT: {{.}}
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc h3.s -o h3.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc h4.s -o h4.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console /safeseh:no h3.obj h4.obj \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}h3.obj : error LNK2019: unresolved external symbol "int __cdecl fh(int)" (?fh@@YAHH@Z) referenced in function _main{{$}}
# C4-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C4-NEXT: {{^}}    @fh@8{{$}}
# C4-NEXT: {{^}}    _fh{{$}}
# C4-NEXT: {{^}}    _fh@4{{$}}
# C4-NEXT: {{^}}h3.obj : error LNK2019: unresolved external symbol _fc referenced in function _main{{$}}
# C4-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# C4-NEXT: {{^}}    _fc@4{{$}}
# C4-NEXT: {{^}}h3.exe : fatal error LNK1120: 2 unresolved externals{{$}}
# C4-NOT: {{.}}

## A section-relative reference to an unresolved symbol does not stop /FORCE.
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc sr.s -o sr.obj
# RUN: rm -rf c5 && mkdir c5 && cp sr.obj c5 && cd c5
# RUN: lld-link /nologo /entry:main /subsystem:console /force sr.obj | FileCheck --check-prefix=C5 %s
# RUN: ls sr.exe
# RUN: cd ..
# C5:      {{^}}sr.obj : error LNK2001: unresolved external symbol foo{{$}}
# C5-NEXT: {{^}}sr.exe : warning LNK4088: image being generated due to /FORCE option; image may not run{{$}}
# C5-NOT: {{.}}

#--- d.s
.data
.quad foo
.section .text$m,"xr"
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call foo
  call bar
  ret
.section .rdata,"dr"
.quad bar

#--- h.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call "?fh@@YAHH@Z"
  call fc
  call "__imp_?fh@@YAHH@Z"
  call "?fd@S@@QEAAXXZ"
  ret

#--- h2.s
.text
.def "?fh@@YAHD@Z"; .scl 2; .type 32; .endef
.globl "?fh@@YAHD@Z"
"?fh@@YAHD@Z":
  ret
.def "fh"; .scl 2; .type 32; .endef
.globl "fh"
"fh":
  ret
.def "fh@@8"; .scl 2; .type 32; .endef
.globl "fh@@8"
"fh@@8":
  ret
.def "?fc@@YAHXZ"; .scl 2; .type 32; .endef
.globl "?fc@@YAHXZ"
"?fc@@YAHXZ":
  ret
.def "?fh@S@@QEAAXXZ"; .scl 2; .type 32; .endef
.globl "?fh@S@@QEAAXXZ"
"?fh@S@@QEAAXXZ":
  ret
.def "?fd@@YAXXZ"; .scl 2; .type 32; .endef
.globl "?fd@@YAXXZ"
"?fd@@YAXXZ":
  ret

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- h3.s
.text
.def "_main"; .scl 2; .type 32; .endef
.globl "_main"
"_main":
  call "?fh@@YAHH@Z"
  call _fc
  ret

#--- h4.s
.text
.def "_fh"; .scl 2; .type 32; .endef
.globl "_fh"
"_fh":
  ret
.def "_fh@4"; .scl 2; .type 32; .endef
.globl "_fh@4"
"_fh@4":
  ret
.def "@fh@8"; .scl 2; .type 32; .endef
.globl "@fh@8"
"@fh@8":
  ret
.def "_fc@4"; .scl 2; .type 32; .endef
.globl "_fc@4"
"_fc@4":
  ret

#--- sr.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret
.data
.secrel32 foo
