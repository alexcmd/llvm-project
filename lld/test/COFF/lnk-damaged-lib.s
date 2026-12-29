# REQUIRES: x86
## Damaged libraries as link.exe 14.51 treats them (probed). A count or an offset
## past the end of the file used to crash lld-link, and a cut member linked.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc m.s -o m.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc n.s -o n.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc f.s -o f.obj
# RUN: llvm-lib /nologo /out:l.lib f.obj
# RUN: %python damage.py l.lib
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1107 -- lld-link /nologo /entry:main /subsystem:console m.obj head.lib \
# RUN:   | FileCheck --check-prefix=C1 %s
# C1:      {{^}}head.lib : fatal error LNK1107: invalid or corrupt file: cannot read at 0x14{{$}}
# C1-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1106 -- lld-link /nologo /entry:main /subsystem:console m.obj dir1.lib \
# RUN:   | FileCheck --check-prefix=C2 %s
# C2:      {{^}}dir1.lib : fatal error LNK1106: invalid file or disk full: cannot seek to 0x4E{{$}}
# C2-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1107 -- lld-link /nologo /entry:main /subsystem:console m.obj head2.lib \
# RUN:   | FileCheck --check-prefix=C3 %s
# C3:      {{^}}head2.lib : fatal error LNK1107: invalid or corrupt file: cannot read at 0x6C{{$}}
# C3-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj dir2.lib \
# RUN:   | FileCheck --check-prefix=C4 %s
# C4:      {{^}}dir2.lib : fatal error LNK1127: library is corrupt{{$}}
# C4-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1107 -- lld-link /nologo /entry:main /subsystem:console m.obj mhead.lib \
# RUN:   | FileCheck --check-prefix=C5 %s
# C5:      {{^}}mhead.lib : fatal error LNK1107: invalid or corrupt file: cannot read at 0xB8{{$}}
# C5-NOT: {{.}}
# RUN: rm -rf c6 && mkdir c6 && cp m.obj mdata.lib c6 && cd c6
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj mdata.lib \
# RUN:   | FileCheck --check-prefix=C6 %s
# RUN: not ls m.exe
# RUN: cd ..
# C6:      {{^}}mdata.lib : fatal error LNK1127: library is corrupt{{$}}
# C6-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj count1.lib \
# RUN:   | FileCheck --check-prefix=C7 %s
# C7:      {{^}}count1.lib : fatal error LNK1127: library is corrupt{{$}}
# C7-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj count2.lib \
# RUN:   | FileCheck --check-prefix=C8 %s
# C8:      {{^}}count2.lib : fatal error LNK1127: library is corrupt{{$}}
# C8-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj syms2.lib \
# RUN:   | FileCheck --check-prefix=C9 %s
# C9:      {{^}}syms2.lib : fatal error LNK1127: library is corrupt{{$}}
# C9-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj offset.lib \
# RUN:   | FileCheck --check-prefix=C10 %s
# C10:      {{^}}offset.lib : fatal error LNK1127: library is corrupt{{$}}
# C10-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /entry:main /subsystem:console m.obj nodir.lib \
# RUN:   | FileCheck --check-prefix=C11 %s
# C11:      {{^}}nodir.lib : warning LNK4003: invalid library format; library ignored{{$}}
# C11-NEXT: {{^}}m.obj : error LNK2019: unresolved external symbol f referenced in function main{{$}}
# C11-NEXT: {{^}}m.exe : fatal error LNK1120: 1 unresolved externals{{$}}
# C11-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1107 -- lld-link /nologo /entry:main /subsystem:console m.obj sub/head.lib \
# RUN:   | FileCheck --check-prefix=C12 %s
# C12:      {{^}}sub\head.lib : fatal error LNK1107: invalid or corrupt file: cannot read at 0x14{{$}}
# C12-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1107 -- lld-link /nologo /entry:main /subsystem:console m.obj sub/short.obj \
# RUN:   | FileCheck --check-prefix=C13 %s
# C13:      {{^}}sub\short.obj : fatal error LNK1107: invalid or corrupt file: cannot read at 0x13{{$}}
# C13-NOT: {{.}}

## Only a library that is searched for a symbol is opened.
# RUN: rm -rf c14 && mkdir c14 && cp n.obj head.lib c14 && cd c14
# RUN: lld-link /nologo /entry:main /subsystem:console n.obj head.lib | count 0
# RUN: ls n.exe
# RUN: cd ..
# RUN: rm -rf c15 && mkdir c15 && cp n.obj count2.lib c15 && cd c15
# RUN: lld-link /nologo /entry:main /subsystem:console n.obj count2.lib | count 0
# RUN: ls n.exe
# RUN: cd ..
# RUN: rm -rf c16 && mkdir c16 && cp n.obj offset.lib c16 && cd c16
# RUN: lld-link /nologo /entry:main /subsystem:console n.obj offset.lib | count 0
# RUN: ls n.exe
# RUN: cd ..
# RUN: rm -rf c17 && mkdir c17 && cp n.obj nodir.lib c17 && cd c17
# RUN: lld-link /nologo /entry:main /subsystem:console n.obj nodir.lib | count 0
# RUN: ls n.exe
# RUN: cd ..
# RUN: rm -rf c18 && mkdir c18 && cp m.obj l.lib count2.lib c18 && cd c18
# RUN: lld-link /nologo /entry:main /subsystem:console m.obj l.lib count2.lib | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console m.obj count2.lib l.lib \
# RUN:   | FileCheck --check-prefix=C19 %s
# C19:      {{^}}count2.lib : fatal error LNK1127: library is corrupt{{$}}
# C19-NOT: {{.}}
# RUN: rm -rf c20 && mkdir c20 && cp m.obj l.lib nodir.lib c20 && cd c20
# RUN: lld-link /nologo /entry:main /subsystem:console m.obj nodir.lib l.lib \
# RUN:   | FileCheck --check-prefix=C20 %s
# RUN: ls m.exe
# RUN: cd ..
# C20:      {{^}}nodir.lib : warning LNK4003: invalid library format; library ignored{{$}}
# C20-NOT: {{.}}
# RUN: rm -rf c21 && mkdir c21 && cp m.obj l.lib nodir.lib c21 && cd c21
# RUN: lld-link /nologo /entry:main /subsystem:console /ignore:4003 m.obj nodir.lib l.lib | count 0
# RUN: ls m.exe
# RUN: cd ..
# RUN: rm -rf c22 && mkdir c22 && cp m.obj l.lib nodir.lib c22 && cd c22
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4003 -- lld-link /nologo /entry:main /subsystem:console /wx m.obj nodir.lib l.lib \
# RUN:   | FileCheck --check-prefix=C22 %s
# RUN: not ls m.exe
# RUN: cd ..
# C22:      {{^}}nodir.lib : warning LNK4003: invalid library format; library ignored{{$}}
# C22-NEXT: {{^}}LINK : error LNK1218: warning treated as error; no output file generated{{$}}
# C22-NOT: {{.}}
# RUN: lld-link /nologo /entry:main /subsystem:console n.obj /wholearchive:nodir.lib \
# RUN:   | FileCheck --check-prefix=C23 %s
# C23:      {{^}}nodir.lib : warning LNK4003: invalid library format; library ignored{{$}}
# C23-NOT: {{.}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1127 -- lld-link /nologo /entry:main /subsystem:console n.obj /wholearchive:mdata.lib \
# RUN:   | FileCheck --check-prefix=C24 %s
# C24:      {{^}}mdata.lib : fatal error LNK1127: library is corrupt{{$}}
# C24-NOT: {{.}}

## An archive in the GNU format is no damaged one.
# RUN: llvm-ar rcs --format=gnu gnu.lib f.obj
# RUN: rm -rf c25 && mkdir c25 && cp m.obj gnu.lib c25 && cd c25
# RUN: lld-link /nologo /entry:main /subsystem:console m.obj gnu.lib | count 0
# RUN: ls m.exe
# RUN: cd ..

#--- m.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  call f
  ret

#--- n.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret

#--- f.s
.text
.def "f"; .scl 2; .type 32; .endef
.globl "f"
"f":
  ret

#--- damage.py
import os, struct, sys

b = open(sys.argv[1], "rb").read()
second = 8 + 60 + int(b[56:66]) + int(b[56:66]) % 2
member = b.index(b"f.obj/")


def put(name, data):
    open(name, "wb").write(data)


def patch(at, data):
    return b[:at] + data + b[at + len(data) :]


os.makedirs("sub", exist_ok=True)
put("sub/short.obj", open("f.obj", "rb").read()[:19])
put("sub/head.lib", b[:20])
put("head.lib", b[:20])
put("dir1.lib", b[:75])
put("head2.lib", b[: second + 30])
put("dir2.lib", b[: second + 66])
put("mhead.lib", b[: member + 30])
put("mdata.lib", b[: member + 100])
put("count1.lib", patch(68, b"\x00\xff\xff\xff"))
put("count2.lib", patch(second + 60, b"\xff\xff\xff\x00"))
put("syms2.lib", patch(second + 68, b"\xff\xff\xff\x00"))
put("offset.lib", patch(second + 64, b"\xff\xff\xff\x00"))
put("nodir.lib", b[:8] + b[member:])
