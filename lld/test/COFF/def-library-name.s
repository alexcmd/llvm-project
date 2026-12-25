# REQUIRES: x86
## link.exe 14.51 (probed): the LIBRARY or NAME of the .def file names the image
## in its export directory and in the import library, whatever /OUT says; the
## statement, not /DLL, gives the default extension. A drive or a directory in
## the name is ignored with LNK4093.
# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc a.s -o a.obj

# RUN: lld-link /dll /noentry /def:lib.def /out:x1.dll a.obj /ignore:4070 | FileCheck --check-prefix=QUIET %s
# RUN: llvm-objdump -p x1.dll | FileCheck --check-prefix=EDATA -DNAME=zlib.dll %s
# RUN: llvm-ar t x1.lib | FileCheck --check-prefix=IMPLIB -DNAME=zlib.dll %s
# RUN: lld-link /entry:f /subsystem:console /def:lib.def /out:x2.exe a.obj /ignore:4070 | FileCheck --check-prefix=QUIET %s
# RUN: llvm-objdump -p x2.exe | FileCheck --check-prefix=EDATA -DNAME=zlib.dll %s
# RUN: llvm-ar t x2.lib | FileCheck --check-prefix=IMPLIB -DNAME=zlib.dll %s
# RUN: lld-link /dll /noentry /def:name.def /out:x3.dll a.obj /ignore:4070
# RUN: llvm-objdump -p x3.dll | FileCheck --check-prefix=EDATA -DNAME=prog.exe %s
# RUN: llvm-ar t x3.lib | FileCheck --check-prefix=IMPLIB -DNAME=prog.exe %s
# EDATA:  DLL name: [[NAME]]{{$}}
# IMPLIB: [[NAME]]
# QUIET-NOT: LNK4070

## Without a .def file, and in MinGW mode, it is the name of the output.
# RUN: lld-link /dll /noentry /export:f /out:x4.dll a.obj
# RUN: llvm-objdump -p x4.dll | FileCheck --check-prefix=EDATA -DNAME=x4.dll %s
# RUN: lld-link -lldmingw /dll /noentry /def:lib.def /out:x5.dll a.obj
# RUN: llvm-objdump -p x5.dll | FileCheck --check-prefix=EDATA -DNAME=x5.dll %s

# RUN: lld-link /dll /noentry /def:path.def a.obj | FileCheck --check-prefix=PATH %s
# PATH:      {{^}}path.def(2) : warning LNK4093: Drive/Directory component ignored in 'LIBRARY' statement{{$}}
# PATH-NEXT: {{^}}   Creating library
# RUN: llvm-objdump -p zz.dll | FileCheck --check-prefix=EDATA -DNAME=zz.dll %s
# RUN: lld-link /entry:f /subsystem:console /def:npath.def a.obj | FileCheck --check-prefix=NPATH %s
# NPATH: {{^}}npath.def(1) : warning LNK4093: Drive/Directory component ignored in 'NAME' statement{{$}}
# RUN: llvm-objdump -p nn.exe | FileCheck --check-prefix=EDATA -DNAME=nn.exe %s
# RUN: lld-link /dll /noentry /def:path.def /ignore:4093 a.obj | FileCheck --check-prefix=IGN %s
# IGN-NOT: LNK4093
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4093 -- lld-link /dll /noentry /def:path.def /wx a.obj \
# RUN:   | FileCheck --check-prefix=WX %s
# WX:      warning LNK4093
# WX-NEXT: LINK : error LNK1218: warning treated as error; no output file generated

#--- lib.def
LIBRARY zlib
EXPORTS
  f
#--- name.def
NAME prog
EXPORTS
  f
#--- path.def
; comment
LIBRARY "some dir\sub/zz.dll"
EXPORTS
  f
#--- npath.def
NAME c:nn
EXPORTS
  f
#--- a.s
.globl f
f:
  ret
