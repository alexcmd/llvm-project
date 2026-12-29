# REQUIRES: x86
## Arguments and values link.exe 14.51 does not take (probed). An argument given
## to a flag is ignored with LNK4056 and the flag counts, or is LNK1117,
## depending on the option. lld-link used to take both for unknown options, and
## wrote the image to a file named after them ("kernel:x.exe").
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: rm -rf c1 && mkdir c1 && cp m.obj c1 && cd c1
# RUN: lld-link /nologo /entry:main /subsystem:console /release:x /kernel:x /nocoffgrpinfo:x -profile:x /BREPRO:1 m.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# RUN: ls m.exe
# RUN: cd ..
# C1:      {{^}}LINK : warning LNK4056: extra arguments ignored for option '/release:x'{{$}}
# C1-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/kernel:x'{{$}}
# C1-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/nocoffgrpinfo:x'{{$}}
# C1-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/profile:x'{{$}}
# C1-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/BREPRO:1'{{$}}
# C1-NOT: {{.}}
# RUN: rm -rf c2 && mkdir c2 && cp m.obj c2 && cd c2
# RUN: lld-link /nologo /dll /noentry:x /noexp:x /noimplib:x /export:main m.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# RUN: ls m.dll
# RUN: not ls m.lib
# RUN: not ls m.exp
# RUN: cd ..
# C2:      {{^}}LINK : warning LNK4056: extra arguments ignored for option '/noentry:x'{{$}}
# C2-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/noexp:x'{{$}}
# C2-NEXT: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/noimplib:x'{{$}}
# C2-NOT: {{.}}

## In command-line order, after the warnings before it.
# RUN: rm -rf c3 && mkdir c3 && cp m.obj c3 && cd c3
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /foo /DYNAMICBASE:x /bar m.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# RUN: not ls m.exe
# RUN: cd ..
# C3:      {{^}}LINK : warning LNK4044: unrecognized option '/foo'; ignored{{$}}
# C3-NEXT: {{^}}LINK : fatal error LNK1117: syntax error in option 'DYNAMICBASE:x'{{$}}
# C3-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /dll:x m.obj \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}LINK : fatal error LNK1117: syntax error in option 'dll:x'{{$}}
# C4-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /driver:x m.obj \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}LINK : fatal error LNK1117: syntax error in option 'driver:x'{{$}}
# C5-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /fixed:x m.obj \
# RUN:   | FileCheck --check-prefix=C6 %s
# C6:      {{^}}LINK : fatal error LNK1117: syntax error in option 'fixed:x'{{$}}
# C6-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /force:x m.obj \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}LINK : fatal error LNK1117: syntax error in option 'force:x'{{$}}
# C7-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /incremental:x m.obj \
# RUN:   | FileCheck --check-prefix=C8 %s
# C8:      {{^}}LINK : fatal error LNK1117: syntax error in option 'incremental:x'{{$}}
# C8-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /largeaddressaware:x m.obj \
# RUN:   | FileCheck --check-prefix=C9 %s
# C9:      {{^}}LINK : fatal error LNK1117: syntax error in option 'largeaddressaware:x'{{$}}
# C9-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /nxcompat:x m.obj \
# RUN:   | FileCheck --check-prefix=C10 %s
# C10:      {{^}}LINK : fatal error LNK1117: syntax error in option 'nxcompat:x'{{$}}
# C10-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /safeseh:x m.obj \
# RUN:   | FileCheck --check-prefix=C11 %s
# C11:      {{^}}LINK : fatal error LNK1117: syntax error in option 'safeseh:x'{{$}}
# C11-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /tsaware:x m.obj \
# RUN:   | FileCheck --check-prefix=C12 %s
# C12:      {{^}}LINK : fatal error LNK1117: syntax error in option 'tsaware:x'{{$}}
# C12-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /cetcompat:x m.obj \
# RUN:   | FileCheck --check-prefix=C13 %s
# C13:      {{^}}LINK : fatal error LNK1117: syntax error in option 'cetcompat:x'{{$}}
# C13-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /DYNAMICBASE:NO:x m.obj \
# RUN:   | FileCheck --check-prefix=C14 %s
# C14:      {{^}}LINK : fatal error LNK1117: syntax error in option 'DYNAMICBASE:NO:x'{{$}}
# C14-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /allowbind:x m.obj \
# RUN:   | FileCheck --check-prefix=C15 %s
# C15:      {{^}}LINK : fatal error LNK1117: syntax error in option 'allowbind:x'{{$}}
# C15-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /highentropyva:x m.obj \
# RUN:   | FileCheck --check-prefix=C16 %s
# C16:      {{^}}LINK : fatal error LNK1117: syntax error in option 'highentropyva:x'{{$}}
# C16-NOT: {{.}}

## A word that is not one of the option's, or an empty one.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /guard:bogus m.obj \
# RUN:   | FileCheck --check-prefix=C17 %s
# C17:      {{^}}LINK : fatal error LNK1117: syntax error in option 'guard:bogus'{{$}}
# C17-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /guard:cf, m.obj \
# RUN:   | FileCheck --check-prefix=C18 %s
# C18:      {{^}}LINK : fatal error LNK1117: syntax error in option 'guard:cf,'{{$}}
# C18-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /ltcg:bogus m.obj \
# RUN:   | FileCheck --check-prefix=C19 %s
# C19:      {{^}}LINK : fatal error LNK1117: syntax error in option 'ltcg:bogus'{{$}}
# C19-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /ltcg:status,off m.obj \
# RUN:   | FileCheck --check-prefix=C20 %s
# C20:      {{^}}LINK : fatal error LNK1117: syntax error in option 'ltcg:status,off'{{$}}
# C20-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /verbose:x m.obj \
# RUN:   | FileCheck --check-prefix=C21 %s
# C21:      {{^}}LINK : fatal error LNK1117: syntax error in option 'verbose:x'{{$}}
# C21-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /errorreport:x m.obj \
# RUN:   | FileCheck --check-prefix=C22 %s
# C22:      {{^}}LINK : fatal error LNK1117: syntax error in option 'errorreport:x'{{$}}
# C22-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /assemblydebug:x m.obj \
# RUN:   | FileCheck --check-prefix=C23 %s
# C23:      {{^}}LINK : fatal error LNK1117: syntax error in option 'assemblydebug:x'{{$}}
# C23-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /debugtype:cv,x m.obj \
# RUN:   | FileCheck --check-prefix=C24 %s
# C24:      {{^}}LINK : fatal error LNK1117: syntax error in option 'debugtype:cv,x'{{$}}
# C24-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /debugtype:cv, m.obj \
# RUN:   | FileCheck --check-prefix=C25 %s
# C25:      {{^}}LINK : fatal error LNK1117: syntax error in option 'debugtype:cv,'{{$}}
# C25-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /delay:x m.obj \
# RUN:   | FileCheck --check-prefix=C26 %s
# C26:      {{^}}LINK : fatal error LNK1117: syntax error in option 'delay:x'{{$}}
# C26-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /delay:unload, m.obj \
# RUN:   | FileCheck --check-prefix=C27 %s
# C27:      {{^}}LINK : fatal error LNK1117: syntax error in option 'delay:unload,'{{$}}
# C27-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /swaprun:cd,x m.obj \
# RUN:   | FileCheck --check-prefix=C28 %s
# C28:      {{^}}LINK : fatal error LNK1117: syntax error in option 'swaprun:cd,x'{{$}}
# C28-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /swaprun:,cd m.obj \
# RUN:   | FileCheck --check-prefix=C29 %s
# C29:      {{^}}LINK : fatal error LNK1117: syntax error in option 'swaprun:,cd'{{$}}
# C29-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /mapinfo:exports,x m.obj \
# RUN:   | FileCheck --check-prefix=C30 %s
# C30:      {{^}}LINK : fatal error LNK1117: syntax error in option 'mapinfo:exports,x'{{$}}
# C30-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /order:o.txt m.obj \
# RUN:   | FileCheck --check-prefix=C31 %s
# C31:      {{^}}LINK : fatal error LNK1117: syntax error in option 'order:o.txt'{{$}}
# C31-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /merge:.a m.obj \
# RUN:   | FileCheck --check-prefix=C32 %s
# C32:      {{^}}LINK : fatal error LNK1117: syntax error in option 'merge:.a'{{$}}
# C32-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /merge:=.b m.obj \
# RUN:   | FileCheck --check-prefix=C33 %s
# C33:      {{^}}LINK : fatal error LNK1117: syntax error in option 'merge:=.b'{{$}}
# C33-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /nologo /entry:main /subsystem:console /section:.a m.obj \
# RUN:   | FileCheck --check-prefix=C34 %s
# C34:      {{^}}LINK : fatal error LNK1117: syntax error in option 'section:.a'{{$}}
# C34-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1137 -- lld-link /nologo /entry:main /subsystem:console /section:.text,Q m.obj \
# RUN:   | FileCheck --check-prefix=C35 %s
# C35:      {{^}}LINK : fatal error LNK1137: invalid argument '.text,Q' specified with /SECTION{{$}}
# C35-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /nologo /entry:main /subsystem:console /dependentloadflag:0x10000 m.obj \
# RUN:   | FileCheck --check-prefix=C36 %s
# C36:      {{^}}LINK : fatal error LNK1147: invalid number specified with option '/dependentloadflag:0x10000'{{$}}
# C36-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /nologo /entry:main /subsystem:console /functionpadmin:zz m.obj \
# RUN:   | FileCheck --check-prefix=C37 %s
# C37:      {{^}}LINK : fatal error LNK1147: invalid number specified with option '/functionpadmin:zz'{{$}}
# C37-NOT: {{.}}

## Good values stay silent.
# RUN: rm -rf c38 && mkdir c38 && cp m.obj c38 && cd c38
# RUN: lld-link /nologo /entry:main /subsystem:console /errorreport:none,send /debugtype:cv,fixup /delay:unload,nobind /swaprun:cd,NET /guard:noxfg /section:.text,ERW m.obj | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1264 -- lld-link /nologo /entry:main /subsystem:console /ltcg:pgi m.obj \
# RUN:   | FileCheck --check-prefix=C39 %s
# C39:      {{^}}LINK : fatal error LNK1264: /GENPROFILE specified but no code generation required; instrumentation failed{{$}}
# C39-NOT: {{.}}

## Warnings about values come in command-line order too; LNK4108,
## only for a good /ALIGN, and LNK1137 follow after the last option.
# RUN: lld-link /nologo /entry:main /subsystem:console /foo /filealign:3 /machine:bogus /align:32 /align:5 /bar m.obj \
# RUN:   | FileCheck --check-prefix=C40 %s
# C40:      {{^}}LINK : warning LNK4044: unrecognized option '/foo'; ignored{{$}}
# C40-NEXT: {{^}}LINK : warning LNK4043: invalid '/FILEALIGN' value 3 (must be power of 2); assumed default{{$}}
# C40-NEXT: {{^}}LINK : warning LNK4012: invalid value 'bogus', must be 'ARM64, ARM64X, EBC, X64, or X86'; option ignored{{$}}
# C40-NEXT: {{^}}LINK : warning LNK4043: invalid '/ALIGN' value 5 (must be power of 2); assumed default{{$}}
# C40-NEXT: {{^}}LINK : warning LNK4044: unrecognized option '/bar'; ignored{{$}}
# C40-NEXT: {{^}}LINK : warning LNK4108: /ALIGN specified without /DRIVER; image may not run{{$}}
# C40-NOT: {{.}}
# RUN: lld-link /nologo /entry:main /subsystem:console /align:32 /driver m.obj | count 0
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1137 -- lld-link /nologo /entry:main /subsystem:console /align:32 /section:.text,Q /bar m.obj \
# RUN:   | FileCheck --check-prefix=C42 %s
# C42:      {{^}}LINK : warning LNK4044: unrecognized option '/bar'; ignored{{$}}
# C42-NEXT: {{^}}LINK : warning LNK4108: /ALIGN specified without /DRIVER; image may not run{{$}}
# C42-NEXT: {{^}}LINK : fatal error LNK1137: invalid argument '.text,Q' specified with /SECTION{{$}}
# C42-NOT: {{.}}

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- q.def
EXPORTS
 main
