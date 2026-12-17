// REQUIRES: system-windows, x86-registered-target
// cl has no /Fa:<file> form: "/Fa:x.asm" is the name ":x.asm", which the file
// system takes for the stream x.asm of the current directory. The compile
// succeeds and writes no visible file (cl 19.51).

// RUN: rm -rf %t && mkdir %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Fa:x.asm /Fox.obj -- %s
// RUN: ls | FileCheck %s --check-prefix=FILES
// FILES-NOT: asm
// FILES: x.obj
// FILES-NOT: asm
// RUN: %python -c "import os; print(open(os.getcwd() + ':x.asm').read())" | FileCheck %s
// CHECK: fa_stream

int fa_stream(void) { return 0; }
