# REQUIRES: x86
## Bad option values as link.exe 14.51 reports them (probed). The value is
## named with the option as written, without its '/' (LNK1117) or with it
## (LNK1147).
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o %t.obj %s

## An unknown /MACHINE value is a warning and ignored.
# RUN: lld-link /out:%t.exe /entry:main /machine:bogus %t.obj | FileCheck --check-prefix=MACHINE %s
# MACHINE: {{^}}LINK : warning LNK4012: invalid value 'bogus', must be 'ARM64, ARM64X, EBC, X64, or X86'; option ignored{{$}}
# RUN: lld-link /out:%t.exe /entry:main /machine:bogus /machine:x64 %t.obj | FileCheck --check-prefix=MACHINE %s

## /ALIGN and /FILEALIGN not a power of two (0 too): a warning, the default
## is kept.
# RUN: lld-link /out:%t.exe /entry:main /driver /align:3 %t.obj | FileCheck --check-prefix=ALIGN3 %s
# ALIGN3: {{^}}LINK : warning LNK4043: invalid '/ALIGN' value 3 (must be power of 2); assumed default{{$}}
# RUN: lld-link /out:%t.exe /entry:main /driver /align:0 %t.obj | FileCheck --check-prefix=ALIGN0 %s
# ALIGN0: {{^}}LINK : warning LNK4043: invalid '/ALIGN' value 0 (must be power of 2); assumed default{{$}}
# RUN: lld-link /out:%t.exe /entry:main /filealign:0x300 %t.obj | FileCheck --check-prefix=FILEALIGN %s
# FILEALIGN: {{^}}LINK : warning LNK4043: invalid '/FILEALIGN' value 768 (must be power of 2); assumed default{{$}}
# RUN: llvm-readobj --file-headers %t.exe | FileCheck --check-prefix=DEFAULTALIGN %s
# DEFAULTALIGN: FileAlignment: 512

## Not a number: LNK1147.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /align:zz %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/align:zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /FILEALIGN:zz %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/FILEALIGN:zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /base:zz %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/base:zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /STACK:zz %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/STACK:zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /heap:0x1000,zz %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/heap:0x1000,zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /version:70000 %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/version:70000 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:%t.exe /entry:main /OSVERSION:70000 %t.obj \
# RUN:   | FileCheck --check-prefix=NUM -DOPT=/OSVERSION:70000 %s
# NUM: {{^}}LINK : fatal error LNK1147: invalid number specified with option '[[OPT]]'{{$}}

## A value of the wrong form: LNK1117.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /subsystem:bogus %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=subsystem:bogus %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /SUBSYSTEM:CONSOLE,zz %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=SUBSYSTEM:CONSOLE,zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /OPT:bogus %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=OPT:bogus %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /OPT:REF,NOWIN98 %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=OPT:REF,NOWIN98 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /OPT:icf=x %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=OPT:icf=x %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /debug:bogus %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=debug:bogus %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /version:zz %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=version:zz %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /version:1.2.3 %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=version:1.2.3 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /OSVERSION:zz %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=OSVERSION:zz %s
# SYNTAX: {{^}}LINK : fatal error LNK1117: syntax error in option '[[OPT]]'{{$}}

# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link /out:%t.exe /entry:main /OPT:safeicf %t.obj \
# RUN:   | FileCheck --check-prefix=SYNTAX -DOPT=OPT:safeicf %s

## lld-link's own lld* /OPT values (LLVM's CMake passes /opt:lldlto=0 under
## LTO) and /DEBUG values stay accepted; /OPT:SAFEICF only in MinGW mode.
# RUN: lld-link /out:%t.exe /entry:main /opt:lldlto=2 /debug:dwarf %t.obj
# RUN: lld-link -lldmingw /out:%t.exe /entry:main /opt:safeicf %t.obj

## The mingw driver keeps lld's messages.
# RUN: env LLD_IN_TEST=1 not lld-link -lldmingw /out:%t.exe /entry:main /machine:bogus %t.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=MINGW %s
# MINGW: unknown /machine argument: bogus

.text
.globl main
main:
  ret
