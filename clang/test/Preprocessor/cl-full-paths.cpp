// REQUIRES: x86-registered-target
// cl 19.44 /FC (observed): full, normalized paths in __FILE__, __builtin_FILE(),
// diagnostics, /E line directives and #line names, of every file; /pathmap maps
// the full path. /showIncludes does not change. /ZI implies /FC, /Zi does not.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FC /Iinc -- src/d/../m.cpp | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FC /Iinc -- %t/src/./m.cpp | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /ZI /Iinc -- src/d/../m.cpp | FileCheck %s
// CHECK: main "{{([A-Za-z]:|/).*}}cl-full-paths.cpp.tmp{{(\\\\|/)}}src{{(\\\\|/)}}m.cpp"
// CHECK: d2 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}d{{(\\\\|/)}}d2.h"
// CHECK: i1 "{{([A-Za-z]:|/).*(\\\\|/)}}inc{{(\\\\|/)}}i1.h"
// CHECK: i2 "{{([A-Za-z]:|/).*(\\\\|/)}}inc{{(\\\\|/)}}i2.h"
// CHECK: line "{{([A-Za-z]:|/).*(\\\\|/)}}bar.txt"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Zi /Iinc -- src/m.cpp | FileCheck --check-prefix=NOFC %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /ZI /Z7 /Iinc -- src/m.cpp | FileCheck --check-prefix=NOFC %s
// NOFC: main "src/m.cpp"
// NOFC: line "foo/../bar.txt"

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /FC /Iinc -- src/m.cpp | FileCheck --check-prefix=LINE %s
// LINE: #line 1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}m.cpp"
// LINE-NOT: <built-in>
// LINE: #line 1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}d{{(\\\\|/)}}d2.h"{{$}}
// LINE: #line 50 "{{([A-Za-z]:|/).*(\\\\|/)}}bar.txt"

// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /FC /showIncludes /Iinc -- src/e.cpp 2>&1 | FileCheck --check-prefix=DIAG %s
// DIAG-DAG: Note: including file: inc{{[/\\]}}e.h
// DIAG-DAG: {{^([A-Za-z]:|/).*inc[/\\]}}e.h(1,9): error: use of undeclared identifier 'nope'
// DIAG-DAG: {{^([A-Za-z]:|/).*src[/\\]}}e.cpp(2,9): error: use of undeclared identifier 'nope2'

// The relative names no longer match, the full ones do.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FC /experimental:deterministic /pathmap:src=Y /pathmap:%t=X:/root /Iinc -- src/m.cpp | FileCheck --check-prefix=MAP %s
// MAP: main "X:/root{{(\\\\|/)}}src{{(\\\\|/)}}m.cpp"
// MAP: i1 "X:/root{{(\\\\|/)}}inc{{(\\\\|/)}}i1.h"

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /FC /Iinc /DOK /clang:-S /clang:-emit-llvm /Fob.ll -- src/b.cpp
// RUN: FileCheck --check-prefix=IR %s < b.ll
// IR: c"{{([A-Za-z]:|/).*src(\\\\|/)}}b.cpp\00"
// IR-NOT: c"src

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /FC -### -- src/m.cpp 2>&1 | FileCheck --check-prefix=FLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /ZI -### -- src/m.cpp 2>&1 | FileCheck --check-prefix=FLAG %s
// FLAG: "-fms-full-paths"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Zi -### -- src/m.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /ZI /Zi -### -- src/m.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// NOFLAG-NOT: "-fms-full-paths"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /FC -### -- m.obj 2>&1 | FileCheck --check-prefix=LINKONLY %s
// LINKONLY-NOT: unused

//--- src/m.cpp
main __FILE__
#include "d/../d/d2.h"
#include <i1.h>
#line 50 "foo/../bar.txt"
line __FILE__
//--- src/d/d2.h
d2 __FILE__
//--- inc/i1.h
i1 __FILE__
#include "./i2.h"
//--- inc/i2.h
i2 __FILE__
//--- inc/e.h
int e = nope;
//--- src/e.cpp
#include <e.h>
int f = nope2;
//--- src/b.cpp
const char *a = __builtin_FILE();
//--- m.obj
