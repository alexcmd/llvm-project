# REQUIRES: x86, system-windows
# openrt F233: the module names of an import library (link.exe style: "foo.dll"
# and "Import:foo.dll", Obj = the library) follow /pathmap like the other
# module names: a POSIX root keeps '/' in the rest of the path (the ASan DLL's
# PDB read "\openrt-sdk\Lib\...\kernel32.lib"); a Windows root stays '\'.

# RUN: rm -rf %t && split-file %s %t && mkdir -p %t/lib
# RUN: llvm-lib -machine:x64 -def:%t/foo.def -out:%t/lib/foo.lib
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc %t/main.s -o %t/main.obj
# RUN: cd %t && lld-link -debug -brepro "-pathmap:%t\lib=/openrt-sdk/Lib" -entry:main -nodefaultlib -out:out.exe -pdb:out.pdb main.obj lib/foo.lib
# RUN: llvm-pdbutil dump -modules %t/out.pdb | FileCheck --check-prefix=POSIX %s
# RUN: cd %t && lld-link -debug -brepro "-pathmap:%t\lib=X:\sdk" -entry:main -nodefaultlib -out:out2.exe -pdb:out2.pdb main.obj lib/foo.lib
# RUN: llvm-pdbutil dump -modules %t/out2.pdb | FileCheck --check-prefix=WIN %s

# POSIX: Mod 0001 | `foo.dll`:
# POSIX: Obj: `/openrt-sdk/Lib/foo.lib`:
# POSIX: Mod 0002 | `Import:foo.dll`:
# POSIX: Obj: `/openrt-sdk/Lib/foo.lib`:

# WIN: Mod 0001 | `foo.dll`:
# WIN: Obj: `X:\sdk\foo.lib`:
# WIN: Mod 0002 | `Import:foo.dll`:
# WIN: Obj: `X:\sdk\foo.lib`:

#--- foo.def
LIBRARY foo.dll
EXPORTS
  f

#--- main.s
  .text
  .globl main
main:
  callq f
  retq
