# REQUIRES: x86
## F234: link.exe 14.51 (measured) takes /experimental:deterministic for
## /Brepro, and /Brepro:x for /Brepro with LNK4056.

# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc %s -o a.obj
# RUN: lld-link /nologo /dll /noentry /Brepro /out:a.dll a.obj | count 0
# RUN: cp a.dll brepro.dll
# RUN: lld-link /nologo /dll /noentry /EXPERIMENTAL:Deterministic /out:a.dll a.obj | count 0
# RUN: cmp a.dll brepro.dll
# RUN: lld-link /nologo /dll /noentry /Brepro:NO /out:a.dll a.obj | FileCheck --check-prefix=NO %s
# NO: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/Brepro:NO'{{$}}
# RUN: cmp a.dll brepro.dll
# RUN: lld-link /nologo /dll /noentry /experimental:deterministic,x /out:a.dll a.obj | FileCheck --check-prefix=X %s
# X: {{^}}LINK : warning LNK4056: extra arguments ignored for option '/experimental:deterministic,x'{{$}}
# RUN: cmp a.dll brepro.dll

  .globl f
f:
  ret
