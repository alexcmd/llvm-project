// CL-DIAG-STDOUT (F50): where the diagnostics go. cl 19.51 (observed): to the
// standard output, between the source name and what else it prints there, and
// before the JSON of /sourceDependencies-. To the standard error under /E, /EP,
// /P and /scanDependencies. Messages about the command line are always there.
// Ours stay on the standard error too if an option that cl does not have sends
// an output to the standard output.

// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cl} = %clang_cl --target=x86_64-pc-windows-msvc /nologo /W3

// RUN: %{cl} /c /Foa.obj -- a.c 2>a.err | FileCheck --check-prefix=WARN %s
// RUN: count 0 < a.err
// RUN: %{cl} /Zs /showIncludes -- a.c 2>a.err | FileCheck --check-prefixes=WARN,SHOW %s
// RUN: count 0 < a.err
// RUN: %{cl} /Zs /sourceDependencies- -- a.c 2>a.err | FileCheck --check-prefixes=WARN,JSON %s
// RUN: count 0 < a.err
// RUN: %{cl} /c /Foa.obj -fno-integrated-cc1 -- a.c 2>a.err | FileCheck --check-prefix=WARN %s
// RUN: count 0 < a.err
// WARN: {{^}}a.c
// SHOW: Note: including file: {{.*}}a.h
// WARN: a.c(2,{{[0-9]+}}): warning:
// WARN: 1 warning generated.
// JSON: {{^}}{

// RUN: not %{cl} /c /Foe.obj -- e.c 2>e.err | FileCheck --check-prefix=ERROR %s
// RUN: count 0 < e.err
// ERROR: e.c(1,{{[0-9]+}}): error:
// ERROR: 1 error generated.

// RUN: %{cl} /E -- p.c 2>p.err | FileCheck --check-prefix=NONE %s
// RUN: FileCheck --check-prefix=PP %s < p.err
// RUN: %{cl} /EP -- p.c 2>p.err | FileCheck --check-prefix=NONE %s
// RUN: FileCheck --check-prefix=PP %s < p.err
// RUN: %{cl} /P /Fip.i -- p.c 2>p.err | count 0
// RUN: FileCheck --check-prefix=PP %s < p.err
// RUN: %{cl} /clang:-S /clang:-emit-llvm /clang:-o- -- p.c 2>p.err | FileCheck --check-prefixes=NONE %s
// RUN: FileCheck --check-prefix=PP %s < p.err
// NONE-NOT: warning:
// PP: p.c(1,{{[0-9]+}}): warning:

// RUN: %{cl} /c /Foa.obj /bogus_option -- e0.c 2>&1 >o.out | FileCheck --check-prefix=CMD %s
// RUN: FileCheck --check-prefix=NONE %s < o.out
// CMD: Command line warning D9002 : {{.*}}/bogus_option

// The gcc-style driver and cc1 alone keep the standard error.
// RUN: %clang --target=x86_64-pc-windows-msvc -fsyntax-only p.c 2>&1 >/dev/null | FileCheck --check-prefix=GNU %s
// GNU: p.c:1:{{[0-9]+}}: warning:

//--- a.h
int h;
//--- a.c
#include "a.h"
char *f(int *p) { return p; }
//--- e.c
int x = nope;
//--- p.c
#warning from p
int p;
//--- e0.c
int e0;
