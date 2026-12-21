# REQUIRES: x86
## Unresolved symbols and a few object and order-file warnings as link.exe
## 14.51 prints them (probed): /INCLUDE symbols first (LINK when no object
## references them), then the symbols of the objects in file and symbol
## order, one line per referencing file; only the first may be LNK2019 (a
## reference from inside a function). C++ names are shown undecorated and
## decorated; a global function name is followed by the defined functions of
## that name. Then LNK1120 on the output, exit 1120.
# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc b.s -o b.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc c.s -o c.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc a32.s -o a32.obj

# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /out:u.exe /entry:main /include:inc a.obj b.obj \
# RUN:   | FileCheck --check-prefix=UNRES %s
# UNRES:      {{^}}LINK : error LNK2001: unresolved external symbol inc{{$}}
# UNRES-NEXT: {{^}}a.obj : error LNK2019: unresolved external symbol foo referenced in function main{{$}}
# UNRES-NEXT: {{^}}b.obj : error LNK2001: unresolved external symbol foo{{$}}
# UNRES-NEXT: {{^}}a.obj : error LNK2019: unresolved external symbol "void __cdecl f3(int)" (?f3@@YAXH@Z) referenced in function main{{$}}
# UNRES-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# UNRES-NEXT: {{^}}    "void __cdecl f3(long)" (?f3@@YAXJ@Z){{$}}
# UNRES-NEXT: {{^}}a.obj : error LNK2019: unresolved external symbol "__declspec(dllimport) void __cdecl g(void)" (__imp_?g@@YAXXZ) referenced in function main{{$}}
# UNRES-NEXT: {{^}}a.obj : error LNK2001: unresolved external symbol bar{{$}}
# UNRES-NEXT: {{^}}u.exe : fatal error LNK1120: 5 unresolved externals{{$}}
# UNRES-NOT:  {{.}}

## x86 names are shown decorated.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /out:u32.exe /entry:main a32.obj \
# RUN:   | FileCheck --check-prefix=UNRES32 %s
# UNRES32:      {{^}}a32.obj : error LNK2019: unresolved external symbol _foo referenced in function _main{{$}}
# UNRES32-NEXT: {{^}}a32.obj : error LNK2019: unresolved external symbol @ff@4 referenced in function _main{{$}}
# UNRES32-NEXT: {{^}}u32.exe : fatal error LNK1120: 2 unresolved externals{{$}}

## An object file given twice: LNK4042, named as given.
# RUN: lld-link /out:d.exe /entry:main /subsystem:console c.obj c.obj | FileCheck --check-prefix=DUP %s
# DUP: {{^}}c.obj : warning LNK4042: object specified more than once; extras ignored{{$}}

## /order: a symbol that is not a COMDAT function is LNK4065, a missing one
## LNK4037, both named by the order file as given.
# RUN: lld-link /out:o.exe /entry:main /subsystem:console c.obj /order:@o.txt | FileCheck --check-prefix=ORDER %s
# ORDER:      {{^}}o.txt : warning LNK4065: 'main' cannot be ordered; ignored{{$}}
# ORDER-NEXT: {{^}}o.txt : warning LNK4037: 'nosuch' does not exist; ignored{{$}}

#--- a.s
.text
.def main; .scl 2; .type 32; .endef
.globl main
main:
  call foo
  call "?f3@@YAXH@Z"
  callq *"__imp_?g@@YAXXZ"(%rip)
  ret
.data
.quad bar

#--- b.s
.text
.def "?f3@@YAXJ@Z"; .scl 2; .type 32; .endef
.globl "?f3@@YAXJ@Z"
"?f3@@YAXJ@Z":
  ret
.data
.quad foo

#--- c.s
.text
.globl main
main:
  ret

#--- a32.s
.text
.def _main; .scl 2; .type 32; .endef
.globl _main
_main:
  call _foo
  call "@ff@4"
  ret

#--- o.txt
main
nosuch
