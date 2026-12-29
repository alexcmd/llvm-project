# REQUIRES: x86
## /IGNORE:nnnn of link.exe 14.51 (probed): the warning is not printed and /WX
## does not see it. LNK4044 and LNK4088 cannot be ignored.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc u.s -o u.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc ex.s -o ex.obj
# RUN: lld-link /nologo /entry:main /subsystem:console /filealign:3 /align:32 /kernel:x /ignore:4043,4056 /ignore:4108 m.obj | count 0
# RUN: rm -rf c2 && mkdir c2 && cp m.obj c2 && cd c2
# RUN: lld-link /nologo /entry:main /subsystem:console /WX /filealign:3 /ignore:4043 m.obj | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: rm -rf c3 && mkdir c3 && cp m.obj c3 && cd c3
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4012 -- lld-link /nologo /entry:main /subsystem:console /WX /filealign:3 /machine:bogus /ignore:4043 m.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# RUN: not ls m.exe
# RUN: cd ..
# C3:      {{^}}LINK : warning LNK4012: invalid value 'bogus', must be 'ARM64, ARM64X, EBC, X64, or X86'; option ignored{{$}}
# C3-NEXT: {{^}}LINK : error LNK1218: warning treated as error; no output file generated{{$}}
# C3-NOT: {{.}}
# RUN: lld-link /nologo /entry:main /subsystem:console /WX:4012 /machine:bogus /ignore:4012 m.obj | count 0
# RUN: lld-link /nologo /entry:main /subsystem:console /order:@o.txt /ignore:4037 m.obj m.obj /ignore:4042 | count 0
# RUN: lld-link /nologo /dll /noentry /export:g1 /export:g1,@4 /ignore:4197 /noexp /noimplib ex.obj | count 0
# RUN: lld-link /nologo /entry:main /subsystem:console /foo /ignore:4044 m.obj \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}LINK : warning LNK4044: unrecognized option '/foo'; ignored{{$}}
# C7-NOT: {{.}}
# RUN: lld-link /nologo /entry:main /subsystem:console /force /ignore:4088 u.obj \
# RUN:   | FileCheck --check-prefix=C8 %s
# C8:      {{^}}u.obj : error LNK2019: unresolved external symbol foo referenced in function main{{$}}
# C8-NEXT: {{^}}u.exe : warning LNK4088: image being generated due to /FORCE option; image may not run{{$}}
# C8-NOT: {{.}}

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- u.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call foo
  ret

#--- ex.s
.text
.def "g1"; .scl 2; .type 32; .endef
.globl "g1"
"g1":
  ret

#--- o.txt
nosuch
