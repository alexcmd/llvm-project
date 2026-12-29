# REQUIRES: x86
## F234: /VERBOSE names the library searched, the symbol found, the file that
## refers to it and the member loaded in link.exe's lines (14.51, measured).
## lld's own "Loaded ... for ..." stays. /VERBOSE:LIB: the libraries only.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc p1.s -o p1.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc p2.s -o p2.obj
# RUN: rm -f p.lib && llvm-ar rcs p.lib p1.obj p2.obj
# RUN: lld-link /nologo /entry:main /subsystem:console /nodefaultlib /out:a.exe /verbose main.obj p.lib | FileCheck --strict-whitespace %s
# CHECK:      {{^}}    Searching p.lib:{{$}}
# CHECK:      {{^}}      Found p1{{$}}
# CHECK-NEXT: {{^}}        Referenced in main.obj{{$}}
# CHECK-NEXT: {{^}}        Loaded p.lib(p1.obj){{$}}
# CHECK:      {{^}}      Found "int __cdecl p2(void)" (?p2@@YAHXZ){{$}}
# CHECK-NEXT: {{^}}        Referenced in p.lib(p1.obj){{$}}
# CHECK-NEXT: {{^}}        Loaded p.lib(p2.obj){{$}}

# RUN: lld-link /nologo /entry:main /subsystem:console /nodefaultlib /out:a.exe /verbose:lib main.obj p.lib | FileCheck --check-prefix=ONLY --implicit-check-not=Found --implicit-check-not=Loaded %s
# ONLY: Searching p.lib:

#--- main.s
  .globl main
main:
  call p1
  ret
#--- p1.s
  .globl p1
p1:
  call "?p2@@YAHXZ"
  ret
#--- p2.s
  .globl "?p2@@YAHXZ"
"?p2@@YAHXZ":
  ret
