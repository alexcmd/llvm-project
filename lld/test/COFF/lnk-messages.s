# REQUIRES: x86, aarch64
## Messages as link.exe 14.51 writes them (probed): LNK4217, LNK2005 and
## LNK1169 (LNK4006 and LNK4088 under /FORCE:MULTIPLE), LNK1325, LNK1423,
## LNK4075, LNK4281, LNK1355 and LNK1224, LNK4070, LNK1104. Object files are
## named without their directory, archive members as "lm.lib(lm.obj)".
# RUN: rm -rf %t && split-file %s %t && cd %t && mkdir sub
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc la.s -o la.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc la.s -o sub/la2.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lb.s -o sub/lb.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lc.s -o lc.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc lc32.s -o lc32.obj
# RUN: llvm-mc -filetype=obj -triple=aarch64-windows-msvc lca.s -o lca.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lu.s -o sub/lu.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lh.s -o lh.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc lm.s -o lm.obj
# RUN: llvm-lib /out:sub/lm.lib lm.obj

## LNK2019 and LNK2005 name an object without its directory and an archive
## member as lib(member), the library without its directory too.
# RUN: %python %p/Inputs/exit-code.py 1120 -- lld-link /out:u1.exe /entry:main /subsystem:console \
# RUN:   la.obj sub/lu.obj | FileCheck --check-prefix=UNRES %s
# UNRES:      {{^}}lu.obj : error LNK2019: unresolved external symbol u referenced in function main{{$}}
# UNRES-NEXT: {{^}}u1.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# RUN: %python %p/Inputs/exit-code.py 1120 -- lld-link /out:u2.exe /entry:main /subsystem:console \
# RUN:   la.obj lh.obj sub/lm.lib | FileCheck --check-prefix=MEMBER %s
# MEMBER:      {{^}}lm.lib(lm.obj) : error LNK2005: f already defined in la.obj{{$}}
# MEMBER-NEXT: {{^}}lm.lib(lm.obj) : error LNK2019: unresolved external symbol u2 referenced in function k{{$}}
# MEMBER-NEXT: {{^}}u2.exe : fatal error LNK1120: 1 unresolved externals{{$}}

## A symbol defined in one object and imported (__imp_) by another.
# RUN: lld-link /out:l1.exe /entry:main /subsystem:console la.obj sub/lb.obj \
# RUN:   | FileCheck --check-prefix=IMP %s
# IMP-DAG: {{^}}LINK : warning LNK4217: symbol 'f' defined in 'la.obj' is imported by 'lb.obj' in function 'main'{{$}}
# IMP-DAG: {{^}}LINK : warning LNK4217: symbol '?f2@@YAHXZ (int __cdecl f2(void))' defined in 'la.obj' is imported by 'lb.obj' in function 'main'{{$}}

## Duplicates: LNK2005 when the object is read, LNK1169 after symbol
## resolution (the LNK4217 lines come in between).
# RUN: %python %p/Inputs/exit-code.py 1169 -- lld-link /out:l3.exe /entry:main /subsystem:console \
# RUN:   la.obj sub/lb.obj sub/la2.obj | FileCheck --check-prefix=DUP %s
# DUP-DAG: {{^}}la2.obj : error LNK2005: f already defined in la.obj{{$}}
# DUP-DAG: {{^}}la2.obj : error LNK2005: "int __cdecl f2(void)" (?f2@@YAHXZ) already defined in la.obj{{$}}
# DUP:     {{^}}LINK : warning LNK4217:
# DUP:     {{^}}l3.exe : fatal error LNK1169: one or more multiply defined symbols found{{$}}

# RUN: lld-link /out:l3f.exe /entry:main /subsystem:console /force:multiple \
# RUN:   la.obj sub/lb.obj sub/la2.obj | FileCheck --check-prefix=FORCE %s
# FORCE-DAG: {{^}}la2.obj : warning LNK4006: f already defined in la.obj; second definition ignored{{$}}
# FORCE-DAG: {{^}}la2.obj : warning LNK4006: "int __cdecl f2(void)" (?f2@@YAHXZ) already defined in la.obj; second definition ignored{{$}}
# FORCE:     {{^}}LINK : warning LNK4217:
# FORCE:     {{^}}l3f.exe : warning LNK4088: image being generated due to /FORCE option; image may not run{{$}}
# FORCE-NOT: LNK4088

## /NOENTRY without /DLL; ignored when /ENTRY is given too.
# RUN: %python %p/Inputs/exit-code.py 1325 -- lld-link /out:n1.exe /noentry /subsystem:console lc.obj \
# RUN:   | FileCheck --check-prefix=NOENTRY %s
# NOENTRY: {{^}}LINK : fatal error LNK1325: switch '/NOENTRY' only compatible with DLL; link without '/NOENTRY'{{$}}
# RUN: lld-link /out:n2.exe /noentry /entry:g1 /subsystem:console lc.obj

## /MACHINE:ARM anywhere on the command line (link.exe's second sentence
## names its vendor's older toolchain and is left out).
# RUN: %python %p/Inputs/exit-code.py 1423 -- lld-link /dll /noentry /out:a1.dll /machine:arm lc.obj \
# RUN:   | FileCheck --check-prefix=ARM %s
# RUN: %python %p/Inputs/exit-code.py 1423 -- lld-link /dll /noentry /out:a1.dll /machine:arm /machine:x64 lc.obj \
# RUN:   | FileCheck --check-prefix=ARM %s
# ARM: {{^}}LINK : fatal error LNK1423: ARM32 is no longer a supported target platform{{$}}

## /BASE: an x64 base below 4GB is a warning; a base that is not a multiple
## of 64KB is LNK1224 (x64 and x86).
# RUN: lld-link /dll /noentry /out:b1.dll /base:0x1ABC0000 lc.obj \
# RUN:   | FileCheck --check-prefix=LOW -DBASE=0x1ABC0000 %s
# RUN: %python %p/Inputs/exit-code.py 1224 -- lld-link /dll /noentry /out:b2.dll /base:0x10001000 lc.obj \
# RUN:   | FileCheck --check-prefixes=LOW,BAD -DBASE=0x10001000 %s
# RUN: %python %p/Inputs/exit-code.py 1224 -- lld-link /dll /noentry /out:b3.dll /base:0x180001000 lc.obj \
# RUN:   | FileCheck --check-prefix=BAD -DBASE=0x180001000 --implicit-check-not=LNK4281 %s
# RUN: %python %p/Inputs/exit-code.py 1224 -- lld-link /dll /noentry /safeseh:no /out:b4.dll /base:0x1234 lc32.obj \
# RUN:   | FileCheck --check-prefix=BAD -DBASE=0x1234 --implicit-check-not=LNK4281 %s
# RUN: lld-link /dll /noentry /out:b5.dll /base:0x180000000 lc.obj \
# RUN:   | FileCheck --allow-empty --check-prefix=NONE %s
# RUN: lld-link /dll /noentry /safeseh:no /out:b6.dll /base:0x10000000 lc32.obj \
# RUN:   | FileCheck --allow-empty --check-prefix=NONE %s
# LOW: {{^}}LINK : warning LNK4281: undesirable base address [[BASE]] for x64 image; set base address above 4GB for best ASLR optimization{{$}}
# BAD: {{^}}LINK : fatal error LNK1224: invalid image base [[BASE]]{{$}}
# NONE-NOT: LNK

## The last /LARGEADDRESSAWARE of a DLL is :NO: LNK4075, before LNK4281.
# RUN: lld-link /dll /noentry /out:b7.dll /largeaddressaware:no /base:0x10000000 lc.obj \
# RUN:   | FileCheck --check-prefix=LAA %s
# LAA:      {{^}}LINK : warning LNK4075: ignoring '/LARGEADDRESSAWARE:NO' due to '/DLL' specification{{$}}
# LAA-NEXT: {{^}}LINK : warning LNK4281: undesirable base address 0x10000000 for x64 image;
# RUN: lld-link /dll /noentry /out:b8.dll /largeaddressaware:no /largeaddressaware lc.obj \
# RUN:   | FileCheck --allow-empty --check-prefix=NONE %s

## ARM64: a base below 4GB is LNK1355; above it, not a multiple of 64KB,
## LNK1224.
# RUN: %python %p/Inputs/exit-code.py 1355 -- lld-link /dll /noentry /out:c1.dll /base:0x10000000 lca.obj \
# RUN:   | FileCheck --check-prefix=ARM64LOW %s
# ARM64LOW: {{^}}LINK : fatal error LNK1355: invalid base address 0x10000000; ARM64 image cannot have base address below 4GB{{$}}
# RUN: %python %p/Inputs/exit-code.py 1224 -- lld-link /dll /noentry /out:c2.dll /base:0x140001000 lca.obj \
# RUN:   | FileCheck --check-prefix=BAD -DBASE=0x140001000 %s

## /DEF's LIBRARY naming another file than /OUT: the directive is ignored
## (the import library keeps the LIBRARY name).
# RUN: lld-link /dll /noentry /def:lo.def /out:sub/l9.dll lc.obj | FileCheck --check-prefix=DEFOUT %s
# DEFOUT:      {{^}}   Creating library sub{{[/\\]}}l9.lib and object sub{{[/\\]}}l9.exp{{$}}
# DEFOUT-NEXT: {{^}}l9.exp : warning LNK4070: /OUT:other.dll directive in .EXP differs from output filename 'sub/l9.dll'; ignoring directive{{$}}
# RUN: llvm-ar t sub/l9.lib | FileCheck --check-prefix=DEFLIB %s
# DEFLIB: other.dll
# RUN: lld-link /dll /noentry /def:lo.def /out:sub/OTHER.dll lc.obj \
# RUN:   | FileCheck --check-prefix=DEFSAME --implicit-check-not=LNK4070 %s
# DEFSAME: Creating library
## Without a .exp file the warning names a temporary file, lnk{GUID}.tmp.
# RUN: lld-link /dll /noentry /def:lo.def /out:sub/l10.dll /noexp /noimplib lc.obj \
# RUN:   | FileCheck --check-prefix=DEFTMP %s
# DEFTMP: {{^lnk\{[0-9A-F]{8}-[0-9A-F]{4}-4[0-9A-F]{3}-[89AB][0-9A-F]{3}-[0-9A-F]{12}\}\.tmp}} : warning LNK4070: /OUT:other.dll directive in .EXP differs from output filename 'sub/l10.dll'; ignoring directive{{$}}

## An /OUT naming the import library: the library is written, then LNK1104.
# RUN: %python %p/Inputs/exit-code.py 1104 -- lld-link /dll /noentry /export:g1 /out:l7.lib lc.obj \
# RUN:   | FileCheck --check-prefix=OUTLIB -DOUT=l7.lib %s
# RUN: %python %p/Inputs/exit-code.py 1104 -- lld-link /dll /noentry /export:g1 /out:l8.dll /implib:l8.dll lc.obj \
# RUN:   | FileCheck --check-prefix=OUTLIB -DOUT=l8.dll %s
# OUTLIB:      {{^}}   Creating library [[OUT]] and object {{l[78]}}.exp{{$}}
# OUTLIB-NEXT: {{^}}LINK : fatal error LNK1104: cannot open file '[[OUT]]'{{$}}

#--- la.s
.text
.globl f
.def f; .scl 2; .type 32; .endef
f:
  ret
.globl "?f2@@YAHXZ"
.def "?f2@@YAHXZ"; .scl 2; .type 32; .endef
"?f2@@YAHXZ":
  ret

#--- lb.s
.text
.globl main
.def main; .scl 2; .type 32; .endef
main:
  callq *__imp_f(%rip)
  callq *"__imp_?f2@@YAHXZ"(%rip)
  ret

#--- lc.s
.text
.globl g1
g1:
  ret

#--- lc32.s
.text
.globl _g1
_g1:
  ret

#--- lca.s
.text
.globl g1
g1:
  ret

#--- lu.s
.text
.globl main
.def main; .scl 2; .type 32; .endef
main:
  call u
  ret

#--- lh.s
.text
.globl main
.def main; .scl 2; .type 32; .endef
main:
  call h
  call k
  ret

#--- lm.s
.text
.globl f
f:
  ret
.globl h
h:
  ret
.globl k
.def k; .scl 2; .type 32; .endef
k:
  call u2
  ret

#--- lo.def
LIBRARY other.dll
EXPORTS
  g1
