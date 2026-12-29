// CL-DX-BANNER / LOGO-OPENRT: cl 19.44 and 19.51 print their logo on stderr
// before every run without /nologo: a name/version line, a copyright line and
// an empty line. Ours has that shape, worded as clang-cl openrt. Not with
// /nologo or -###.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck --check-prefix=ERR %s
// ERR: clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+}}{{.*}} for x64
// ERR-NEXT: Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.
// ERR-NOT: Microsoft
// RUN: FileCheck --check-prefix=OUT --input-file=%t.out %s
// OUT-NOT: openrt version

// I-51 G4: an x86 target says "for x86", as cl x86 does.
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck --check-prefix=ERR86 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -m32 /c /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck --check-prefix=ERR86 %s
// ERR86: openrt C/C++ Compiler Version {{[0-9]+\.[0-9]+\.[0-9]+}} for x86

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Fo%t.obj -- %s 2>&1 >/dev/null | count 0
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// HASH-NOT: openrt version

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c 2>&1 | FileCheck --check-prefix=NOSRC %s
// NOSRC: clang-cl openrt version
// NOSRC-NEXT: Copyright (C)
// NOSRC: D8003

int f(void) { return 0; }
