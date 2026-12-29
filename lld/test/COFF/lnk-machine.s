# REQUIRES: x86
## Another machine type, as link.exe 14.51 treats it (probed). An object ends the
## link, before its symbols are read and under /FORCE too.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc f64.s -o f64.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc g64.s -o g64.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc f86.s -o f86.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc fg.s -o fg.obj
# RUN: llvm-lib /nologo /out:l86.lib f86.obj
# RUN: llvm-lib /nologo /out:l64.lib f64.obj
# RUN: llvm-lib /nologo /out:fg64.lib f64.obj g64.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1112 -- lld-link /nologo /entry:main /subsystem:console m.obj f64.obj f86.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# C1:      {{^}}f86.obj : fatal error LNK1112: module machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C1-NOT: {{.}}
# RUN: rm -rf c2 && mkdir c2 && cp f64.obj f86.obj c2 && cd c2
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1112 -- lld-link /nologo /entry:main /subsystem:console /force f64.obj f86.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# RUN: not ls f64.exe
# RUN: cd ..
# C2:      {{^}}f86.obj : fatal error LNK1112: module machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C2-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1112 -- lld-link /nologo /entry:main /subsystem:console /machine:x86 m.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# C3:      {{^}}m.obj : fatal error LNK1112: module machine type 'x64' conflicts with target machine type 'x86'{{$}}
# C3-NOT: {{.}}
# RUN: mkdir -p sub && cp f86.obj sub/f86.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1112 -- lld-link /nologo /entry:main /subsystem:console m.obj sub/f86.obj \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}sub\f86.obj : fatal error LNK1112: module machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C4-NOT: {{.}}

## A library member of another type is left out: its symbol stays unresolved, also
## when a later library has it. The library is named after the symbols, unless a
## member of it was used, or no symbol is left.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console m.obj l86.lib \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C5-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C5-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C5-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console m.obj l86.lib l64.lib \
# RUN:   | FileCheck --check-prefix=C6 %s
# C6:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C6-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C6-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C6-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console l86.lib m.obj l64.lib \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C7-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C7-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C7-NOT: {{.}}
# RUN: rm -rf c8 && mkdir c8 && cp m.obj l86.lib l64.lib c8 && cd c8
# RUN: lld-link /nologo /entry:main /subsystem:console m.obj l64.lib l86.lib | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: rm -rf c9 && mkdir c9 && cp main.obj l86.lib c9 && cd c9
# RUN: lld-link /nologo /entry:main /subsystem:console main.obj l86.lib | count 0
# RUN: ls main.exe
# RUN: cd ..
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console /include:x main.obj l86.lib fg64.lib \
# RUN:   | FileCheck --check-prefix=C10 %s
# C10:      {{^}}LINK : error LNK2001: unresolved external symbol x{{$}}
# C10-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C10-NEXT: {{^}}main.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C10-NOT: {{.}}
# RUN: rm -rf c11 && mkdir c11 && cp fg.obj l86.lib fg64.lib c11 && cd c11
# RUN: lld-link /nologo /entry:main /subsystem:console fg.obj l86.lib fg64.lib | count 0
# RUN: ls fg.exe
# RUN: cd ..
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console /ignore:4272 m.obj l86.lib \
# RUN:   | FileCheck --check-prefix=C12 %s
# C12:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C12-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C12-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4272 -- lld-link /nologo /entry:main /subsystem:console /wx m.obj l86.lib \
# RUN:   | FileCheck --check-prefix=C13 %s
# C13:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C13-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C13-NEXT: {{^}}LINK : error LNK1218: warning treated as error; no output file generated{{$}}
# C13-NOT: {{.}}
# RUN: rm -rf c14 && mkdir c14 && cp m.obj l86.lib c14 && cd c14
# RUN: lld-link /nologo /entry:main /subsystem:console /force m.obj l86.lib \
# RUN:   | FileCheck --check-prefix=C14 %s
# RUN: ls m.exe
# RUN: cd ..
# C14:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C14-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C14-NEXT: {{^}}m.exe : warning LNK4088: image being generated due to /FORCE option; image may not run{{$}}
# C14-NOT: {{.}}
# RUN: rm -rf c15 && mkdir c15 && cp main.obj l86.lib c15 && cd c15
# RUN: lld-link /nologo /entry:main /subsystem:console main.obj /wholearchive:l86.lib | count 0
# RUN: ls main.exe
# RUN: cd ..
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console m.obj /wholearchive:l86.lib \
# RUN:   | FileCheck --check-prefix=C16 %s
# C16:      {{^}}m.obj : error LNK2019: unresolved external symbol "int __cdecl f(void)" (?f@@YAHXZ) referenced in function main{{$}}
# C16-NEXT: {{^}}l86.lib : warning LNK4272: library machine type 'x86' conflicts with target machine type 'x64'{{$}}
# C16-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C16-NOT: {{.}}

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call "?f@@YAHXZ"
  ret

#--- f64.s
.text
.def "?f@@YAHXZ"; .scl 2; .type 32; .endef
.globl "?f@@YAHXZ"
"?f@@YAHXZ":
  ret

#--- g64.s
.text
.def "?g@@YAHXZ"; .scl 2; .type 32; .endef
.globl "?g@@YAHXZ"
"?g@@YAHXZ":
  ret

#--- f86.s
.text
.def "?f@@YAHXZ"; .scl 2; .type 32; .endef
.globl "?f@@YAHXZ"
"?f@@YAHXZ":
  ret

#--- main.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- fg.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call "?f@@YAHXZ"
  call "?g@@YAHXZ"
  ret
