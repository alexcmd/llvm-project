# REQUIRES: x86
## Ordinals and statements of a .def file as link.exe 14.51 reads them (probed).
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: rm -rf c1 && mkdir c1 && cp bad0.def a.obj c1 && cd c1
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad0.def a.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# RUN: not ls a.dll
# RUN: not ls a.lib
# RUN: not ls a.exp
# RUN: cd ..
# C1:      {{^}}bad0.def(2) : fatal error LNK1119: invalid ordinal number '0'{{$}}
# C1-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad1.def a.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# C2:      {{^}}bad1.def(2) : fatal error LNK1119: invalid ordinal number '65536'{{$}}
# C2-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad2.def a.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# C3:      {{^}}bad2.def(2) : fatal error LNK1119: invalid ordinal number 'x'{{$}}
# C3-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad3.def a.obj \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}bad3.def(2) : fatal error LNK1119: invalid ordinal number '-1'{{$}}
# C4-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad4.def a.obj \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}bad4.def(2) : fatal error LNK1119: invalid ordinal number ''{{$}}
# C5-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad5.def a.obj \
# RUN:   | FileCheck --check-prefix=C6 %s
# C6:      {{^}}bad5.def(2) : fatal error LNK1119: invalid ordinal number '0x10'{{$}}
# C6-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /def:bad6.def a.obj \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}bad6.def(3) : fatal error LNK1119: invalid ordinal number '0'{{$}}
# C7-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1118 -- lld-link /nologo /dll /noentry /def:bad7.def a.obj \
# RUN:   | FileCheck --check-prefix=C8 %s
# C8:      {{^}}bad7.def(2) : fatal error LNK1118: syntax error in 'b' statement{{$}}
# C8-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1118 -- lld-link /nologo /dll /noentry /def:bad8.def a.obj \
# RUN:   | FileCheck --check-prefix=C9 %s
# C9:      {{^}}bad8.def(2) : fatal error LNK1118: syntax error in '@2' statement{{$}}
# C9-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1118 -- lld-link /nologo /dll /noentry /def:bad9.def a.obj \
# RUN:   | FileCheck --check-prefix=C10 %s
# C10:      {{^}}bad9.def(2) : fatal error LNK1118: syntax error in 'NONAME' statement{{$}}
# C10-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1104 -- lld-link /nologo /dll /noentry /def:none.def a.obj \
# RUN:   | FileCheck --check-prefix=C11 %s
# C11:      {{^}}LINK : fatal error LNK1104: cannot open file 'none.def'{{$}}
# C11-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /export:a,@0 a.obj \
# RUN:   | FileCheck --check-prefix=C12 %s
# C12:      {{^}}LINK : fatal error LNK1119: invalid ordinal number '0'{{$}}
# C12-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1119 -- lld-link /nologo /dll /noentry /export:a,@65536 a.obj \
# RUN:   | FileCheck --check-prefix=C13 %s
# C13:      {{^}}LINK : fatal error LNK1119: invalid ordinal number '65536'{{$}}
# C13-NOT: {{.}}

## Accepted: a sign, trailing text, 32 bits, lower-case attributes; "@5" on a line
## of its own is an export; ordinals start lower when they do not fit otherwise.
# RUN: rm -rf c14 && mkdir c14 && cp ok.def a.obj c14 && cd c14
# RUN: lld-link /nologo /dll /noentry /def:ok.def a.obj | FileCheck --check-prefix=C14 %s
# RUN: ls a.dll
# RUN: cd ..
# C14:      {{^}}   Creating library a.lib and object a.exp{{$}}
# C14-NOT: {{.}}
# RUN: llvm-objdump -p c14/a.dll | FileCheck --check-prefix=OK %s
# OK:      Ordinal      RVA  Name
# OK-NEXT:       4 {{.*}}
# OK-NEXT:       5 {{.*}} @5
# OK-NEXT:       6 {{.*}} c
# OK-NEXT:       7 {{.*}} a
# RUN: rm -rf c15 && mkdir c15 && cp high.def a.obj c15 && cd c15
# RUN: lld-link /nologo /dll /noentry /def:high.def a.obj | FileCheck --check-prefix=C15 %s
# RUN: ls a.dll
# RUN: cd ..
# C15:      {{^}}   Creating library a.lib and object a.exp{{$}}
# C15-NOT: {{.}}
# RUN: llvm-objdump -p c15/a.dll | FileCheck --check-prefix=HIGH %s
# HIGH:      Ordinal      RVA  Name
# HIGH-NEXT:   65533 {{.*}} b
# HIGH-NEXT:   65534 {{.*}} c
# HIGH-NEXT:   65535 {{.*}} a

## A byte order mark: UTF-8 and UTF-16.
# RUN: %python bom.py
# RUN: rm -rf c16 && mkdir c16 && cp a.obj utf8.def c16 && cd c16
# RUN: lld-link /nologo /dll /noentry /noexp /def:utf8.def a.obj | FileCheck --check-prefix=C16 %s
# RUN: ls a.dll
# RUN: cd ..
# C16:      {{^}}   Creating library a.lib{{$}}
# C16-NOT: {{.}}
# RUN: rm -rf c17 && mkdir c17 && cp a.obj utf16.def c17 && cd c17
# RUN: lld-link /nologo /dll /noentry /noexp /def:utf16.def a.obj | FileCheck --check-prefix=C17 %s
# RUN: ls a.dll
# RUN: cd ..
# C17:      {{^}}   Creating library a.lib{{$}}
# C17-NOT: {{.}}

## Statements link.exe ignores; /IGNORE does not hide LNK4017.
# RUN: lld-link /nologo /dll /noentry /ignore:4017 /def:foo.def a.obj | FileCheck --check-prefix=C18 %s
# C18:      {{^}}foo.def(1) : warning LNK4017: DESCRIPTION statement not supported for the target platform; ignored{{$}}
# C18-NEXT: {{^}}foo.def(2) : warning LNK4017: FOO statement not supported for the target platform; ignored{{$}}
# C18-NEXT: {{^}}foo.def(4) : warning LNK4087: CONSTANT keyword is obsolete; use DATA{{$}}
# C18-NEXT: {{^}}   Creating library a.lib and object a.exp{{$}}
# C18-NOT: {{.}}
# RUN: rm -rf c19 && mkdir c19 && cp foo.def a.obj c19 && cd c19
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4087 -- lld-link /nologo /dll /noentry /wx:4087 /def:foo.def a.obj \
# RUN:   | FileCheck --check-prefix=C19 %s
# RUN: not ls a.dll
# RUN: cd ..
# C19:      {{^}}foo.def(1) : warning LNK4017: DESCRIPTION statement not supported for the target platform; ignored{{$}}
# C19-NEXT: {{^}}foo.def(2) : warning LNK4017: FOO statement not supported for the target platform; ignored{{$}}
# C19-NEXT: {{^}}foo.def(4) : warning LNK4087: CONSTANT keyword is obsolete; use DATA{{$}}
# C19-NEXT: {{^}}LINK : error LNK1218: warning treated as error; no output file generated{{$}}
# C19-NOT: {{.}}

## SECTIONS: the attributes reach the image and the .exp.
# RUN: rm -rf c20 && mkdir c20 && cp sec.def a.obj c20 && cd c20
# RUN: lld-link /nologo /dll /noentry /def:sec.def a.obj | FileCheck --check-prefix=C20 %s
# RUN: ls a.dll
# RUN: cd ..
# C20:      {{^}}   Creating library a.lib and object a.exp{{$}}
# C20-NOT: {{.}}
# RUN: llvm-readobj --sections c20/a.dll | FileCheck --check-prefix=SEC %s
# SEC: Name: .sh
# SEC:      IMAGE_SCN_CNT_INITIALIZED_DATA
# SEC-NEXT: IMAGE_SCN_MEM_READ
# SEC-NEXT: IMAGE_SCN_MEM_SHARED
# SEC-NEXT: IMAGE_SCN_MEM_WRITE
# RUN: llvm-readobj --coff-directives c20/a.exp | FileCheck --check-prefix=SECEXP %s
# SECEXP: /SECTION:.sh,RSW
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1118 -- lld-link /nologo /dll /noentry /def:sec2.def a.obj \
# RUN:   | FileCheck --check-prefix=C21 %s
# C21:      {{^}}sec2.def(4) : fatal error LNK1118: syntax error in 'SECTIONS' statement{{$}}
# C21-NOT: {{.}}

## A decorated name is reported by the .exp.
# RUN: rm -rf c22 && mkdir c22 && cp dec.def a.obj c22 && cd c22
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /dll /noentry /def:dec.def a.obj \
# RUN:   | FileCheck --check-prefix=C22 %s
# RUN: ls a.lib a.exp
# RUN: not ls a.dll
# RUN: cd ..
# C22:      {{^}}   Creating library a.lib and object a.exp{{$}}
# C22-NEXT: {{^}}a.exp : error LNK2001: unresolved external symbol zz@4{{$}}
# C22-NEXT: {{^}}a.dll : fatal error LNK1120: 1 unresolved externals{{$}}
# C22-NOT: {{.}}

#--- a.s
.text
.def "a"; .scl 2; .type 32; .endef
.globl "a"
"a":
  ret
.def "b"; .scl 2; .type 32; .endef
.globl "b"
"b":
  ret
.def "c"; .scl 2; .type 32; .endef
.globl "c"
"c":
  ret
.def "@5"; .scl 2; .type 32; .endef
.globl "@5"
"@5":
  ret
.section .sh,"dw"
.long 1

#--- bad0.def
EXPORTS
 a @0

#--- bad1.def
EXPORTS
 a @65536

#--- bad2.def
EXPORTS
 a @x

#--- bad3.def
EXPORTS
 a @-1

#--- bad4.def
EXPORTS
 a @

#--- bad5.def
EXPORTS
 a @0x10

#--- bad6.def
EXPORTS
 a
 b @0

#--- bad7.def
EXPORTS
 a @1 b

#--- bad8.def
EXPORTS
 a @1 @2

#--- bad9.def
EXPORTS
 a DATA PRIVATE NONAME

#--- ok.def
EXPORTS
 a @+7x
 b @4294967300 noname
 c private
 @5

#--- high.def
EXPORTS
 a @65535
 b
 c

#--- bom.py
t = "EXPORTS\n  a\n"
open("utf8.def", "wb").write(t.encode("utf-8-sig"))
open("utf16.def", "wb").write(b"\xff\xfe" + t.encode("utf-16-le"))

#--- foo.def
DESCRIPTION "x"
FOO
EXPORTS
 a CONSTANT

#--- sec.def
SECTIONS
 .sh READ write Shared
EXPORTS
 a

#--- sec2.def
EXPORTS
 a
SECTIONS
 .sh READ FOO

#--- dec.def
EXPORTS
 zz@4
