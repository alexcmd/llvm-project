# REQUIRES: x86
## F234: an input that is no usable object ends the link with link.exe's message
## (14.51, measured); the LNK number is the exit code. An object cut inside its
## symbol table used to link without its symbols.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj
# RUN: %python cut.py a.obj
# RUN: %python %S/Inputs/exit-code.py 1136 -- lld-link /nologo /dll /noentry /out:a.dll empty.obj | FileCheck --check-prefix=EMPTY %s
# EMPTY: {{^}}empty.obj : fatal error LNK1136: invalid or corrupt file{{$}}
# RUN: %python %S/Inputs/exit-code.py 1107 -- lld-link /nologo /dll /noentry /out:a.dll short.obj | FileCheck --check-prefix=SHORT %s
# SHORT: {{^}}short.obj : fatal error LNK1107: invalid or corrupt file: cannot read at 0x13{{$}}
# RUN: %python %S/Inputs/exit-code.py 1107 -- lld-link /nologo /dll /noentry /out:a.dll sections.obj | FileCheck --check-prefix=SECTIONS %s
# SECTIONS: {{^}}sections.obj : fatal error LNK1107: invalid or corrupt file: cannot read at 0x28{{$}}
# RUN: %python %S/Inputs/exit-code.py 1106 -- lld-link /nologo /dll /noentry /out:a.dll symbols.obj | FileCheck --check-prefix=SYMBOLS %s
# SYMBOLS: {{^}}symbols.obj : fatal error LNK1106: invalid file or disk full: cannot seek to 0x{{[0-9A-F]+$}}
# RUN: %python %S/Inputs/exit-code.py 1136 -- lld-link /nologo /dll /noentry /out:a.dll machine.obj | FileCheck --check-prefix=MACHINE %s
# MACHINE: {{^}}machine.obj : fatal error LNK1136: invalid or corrupt file{{$}}
# RUN: test ! -e a.dll

#--- a.s
  .globl f
f:
  ret
#--- empty.obj
#--- cut.py
import struct, sys

b = open(sys.argv[1], "rb").read()
symtab, = struct.unpack_from("<I", b, 8)
open("short.obj", "wb").write(b[:19])
open("sections.obj", "wb").write(b[:40])
open("symbols.obj", "wb").write(b[:symtab + 18])
open("machine.obj", "wb").write(b"\x34\x12" + b[2:])
