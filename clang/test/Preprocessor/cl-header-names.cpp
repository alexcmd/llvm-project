// CL-HEADER-NAME: cl 19.44 (observed) names a header found in the directory of
// an including file by the full, normalized path of that directory, a separator
// and the name as spelled; a header found through /I by that directory as given;
// the main file as given. In __FILE__, __builtin_FILE(), diagnostics and line
// directives (seventh review).

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP /Iinc -- src/m.cpp | FileCheck %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP /Iinc -- src/d/../m.cpp | FileCheck --check-prefix=DOTS %s
// CHECK: main "src/m.cpp"
// CHECK: h1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}h1.h"
// CHECK: d2 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}d/d2.h"
// CHECK: d3 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}d{{(\\\\|/)}}d3.h"
// CHECK: h4 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}d{{(\\\\|/)}}../h4.h"
// The includer of the includer ("d/d2.h", "src/m.cpp") is searched too.
// CHECK: h5 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}h5.h"
// The directory of "src\d\../h4.h" is "src".
// CHECK: h6 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}h6.h"
// CHECK: h1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}./h1.h"
// CHECK: i1 "inc{{(\\\\|/)}}i1.h"
// CHECK: i2 "{{([A-Za-z]:|/).*(\\\\|/)}}inc{{(\\\\|/)}}i2.h"
// DOTS: main "src/d/../m.cpp"
// DOTS: h1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}h1.h"
// DOTS-NOT: src{.*}..{.*}h1.h
// DOTS: d2

// A forced include found in the current directory.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP /FIfi.h -- m0.cpp | FileCheck --check-prefix=FI %s
// FI: fi "{{([A-Za-z]:|/).*(\\\\|/)}}fi.h"
// FI: main0 "m0.cpp"

// The other names of the header.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Iinc /Fob.obj -- src/b.cpp 2>&1 | FileCheck --check-prefix=DIAG %s
// DIAG: {{^([A-Za-z]:|/).*src[/\\]}}b.h(2,18): error: use of undeclared identifier 'nope'
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /DOK /clang:-S /clang:-emit-llvm /Fob.ll -- src/b.cpp
// RUN: FileCheck --check-prefix=IR %s < b.ll
// IR-DAG: c"{{([A-Za-z]:|/).*src(\\\\|/)}}b.h\00"
// IR-DAG: c"src/b.cpp\00"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E -- src/b.cpp | FileCheck --check-prefix=LINE %s
// LINE: # 1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}b.h" 1

// /showIncludes of a header found in the directory of the includer's includer.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /showIncludes -- src/g.cpp | FileCheck --check-prefix=SHOW %s
// SHOW: Note: including file:  {{([A-Za-z]:|/).*src[/\\]}}n9.h

// The names are those of the cl rules only.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP /Iinc /clang:-fno-ms-cl-rules -- src/m.cpp | FileCheck --check-prefix=CLANG %s
// CLANG: h1 "src{{(\\\\|/)}}h1.h"

//--- src/m.cpp
main __FILE__
#include "h1.h"
#include "d/d2.h"
#include "./h1.h"
#include "i1.h"
//--- src/h1.h
h1 __FILE__
//--- src/d/d2.h
d2 __FILE__
#include "d3.h"
#include "../h4.h"
#include "h5.h"
//--- src/d/d3.h
d3 __FILE__
//--- src/h4.h
h4 __FILE__
//--- src/h5.h
h5 __FILE__
#include "h6.h"
//--- src/h6.h
h6 __FILE__
//--- inc/i1.h
i1 __FILE__
#include "i2.h"
//--- inc/i2.h
i2 __FILE__
//--- fi.h
fi __FILE__
//--- m0.cpp
main0 __FILE__
//--- src/b.h
#ifndef OK
int bad = /*   */nope;
#endif
inline const char *bf() { return __builtin_FILE(); }
//--- src/b.cpp
#include "b.h"
const char *a = bf(), *b = __FILE__;
//--- src/g.cpp
#include "d/g.h"
//--- src/d/g.h
#include "n9.h"
//--- src/n9.h
