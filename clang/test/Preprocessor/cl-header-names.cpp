// REQUIRES: x86-registered-target
// CL-HEADER-NAME: cl 19.44 (observed) names a header found in the directory of
// an including file by the full, normalized path of that directory, a separator
// and the name as spelled; a header found through /I by that directory as given;
// the main file as given. In __FILE__, __builtin_FILE(), diagnostics and line
// directives (seventh review).

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Iinc -- src/m.cpp | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Iinc -- src/d/../m.cpp | FileCheck --check-prefix=DOTS %s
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
// DOTS-NOT: src{{.*}}..{{.*}}h1.h
// DOTS: d2

// The directory of /I as given: a separator or nothing more when it ends with
// one ("./" is dropped).
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /I inc/ -- src/m.cpp | FileCheck --check-prefix=ISLASH %s
// ISLASH: i1 "inc/i1.h"
// ISLASH: i2 "{{([A-Za-z]:|/).*(\\\\|/)}}inc{{(\\\\|/)}}i2.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Iinc// -- src/m.cpp | FileCheck --check-prefix=ISLASH2 %s
// ISLASH2: i1 "inc//i1.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Iinc/./ -- src/m.cpp | FileCheck --check-prefix=IDOTS %s
// IDOTS: i1 "inc/./i1.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /I./inc/ -- src/m.cpp | FileCheck --check-prefix=IDOT %s
// IDOT: i1 "./inc/i1.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /I./ /FIfi.h -- src/d/../m1.cpp | FileCheck --check-prefix=IDOTONLY %s
// IDOTONLY: fi "fi.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /showIncludes /I inc/ -- src/i.cpp 2>&1 | FileCheck --check-prefix=ISHOW %s
// ISHOW: Note: including file: inc/i1.h
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /I inc/ /clang:-fno-ms-cl-rules -- src/m.cpp | FileCheck --check-prefix=ICLANG %s
// ICLANG: i1 "inc{{(\\\\|/)}}i1.h"

// The directory of the main file, then /I: not the current directory (cl
// C1083 for a /FI file found there only).
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FIh6.h -- src/m1.cpp | FileCheck --check-prefix=FIMAIN %s
// FIMAIN: h6 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}h6.h"
// FIMAIN: main1 "src/m1.cpp"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FIboth.h -- src/m1.cpp | FileCheck --check-prefix=FIBOTH %s
// FIBOTH: both-src
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FIfi.h -- src/m1.cpp 2>&1 | FileCheck --check-prefix=FICWD %s
// FICWD: error: 'fi.h' file not found
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FIfi.h /clang:-fno-ms-cl-rules -- src/m1.cpp | FileCheck --check-prefix=FICLANG %s
// FICLANG: fi "

// Not for -include, which is clang's: the current directory first; also with
// the name of a /FI file.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /clang:-include /clang:fi.h -- src/m1.cpp | FileCheck --check-prefix=FICLANG %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /clang:-include /clang:both.h /FIboth.h -- src/m1.cpp | FileCheck --check-prefix=INCFI %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP -Xclang -include -Xclang both.h /FIboth.h -- src/m1.cpp | FileCheck --check-prefix=INCFI %s
// INCFI: both-src
// INCFI: both-cwd
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /FIboth.h /clang:-include /clang:both.h /Fofi.obj -### -- src/m1.cpp 2>&1 | FileCheck --check-prefix=FICC1 %s
// FICC1: "-fms-forced-include" "both.h" "-include" "both.h"
// Nothing marks a /FI file in the text of a diagnostic (ninth review, n4).
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FInope.h -- src/m1.cpp 2>&1 | FileCheck --check-prefix=FINONE %s
// FINONE: <built-in>({{[0-9]+}},10): fatal error: 'nope.h' file not found
// FINONE-NEXT: | #include "nope.h"{{ ?$}}
// Of the same /FI several times (as spelled) the last one is read (cl 19.44,
// observed; ninth review, o4).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /FIa.h /FIb.h /FI a.h /FI./a.h /FIA.h /clang:-include /clang:a.h /Fofi.obj -### -- src/m1.cpp 2>&1 | FileCheck --check-prefix=FITWICE %s
// FITWICE: "-fms-forced-include" "b.h" "-fms-forced-include" "a.h" "-fms-forced-include" "./a.h" "-fms-forced-include" "A.h" "-include" "a.h"

// A forced include next to a main file in the current directory.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /FIfi.h -- m0.cpp | FileCheck --check-prefix=FI %s
// FI: fi "{{([A-Za-z]:|/).*(\\\\|/)}}fi.h"
// FI: main0 "m0.cpp"

// The other names of the header.
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Iinc /Fob.obj -- src/b.cpp 2>&1 | FileCheck --check-prefix=DIAG %s
// DIAG: {{^([A-Za-z]:|/).*src[/\\]}}b.h(2,18): error: use of undeclared identifier 'nope'
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /DOK /clang:-S /clang:-emit-llvm /Fob.ll -- src/b.cpp
// RUN: FileCheck --check-prefix=IR %s < b.ll
// IR-DAG: c"{{([A-Za-z]:|/).*src(\\\\|/)}}b.h\00"
// IR-DAG: c"src/b.cpp\00"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E -- src/b.cpp | FileCheck --check-prefix=LINE %s
// LINE: #line 1 "{{([A-Za-z]:|/).*(\\\\|/)}}src{{(\\\\|/)}}b.h"{{$}}

// /showIncludes of a header found in the directory of the includer's includer.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /showIncludes -- src/g.cpp | FileCheck --check-prefix=SHOW %s
// SHOW: Note: including file:  {{([A-Za-z]:|/).*src[/\\]}}n9.h

// A pair of backslashes counts as escaped in __FILE__ and line directives; the
// name itself keeps both in __builtin_FILE() and diagnostics.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP -- bs.cpp | FileCheck --check-prefix=BSE %s
// BSE: l1 "\\srv\\x.h"
// BSE: l2 "q\\r\\s\\\\t"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E -- bs.cpp | FileCheck --check-prefix=BSL %s
// BSL: #line 5 "\\srv\\x.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /Fobs.ll -- bsf.cpp
// RUN: FileCheck --check-prefix=BSIR %s < bs.ll
// BSIR-DAG: c"\\srv\\x.h\00"
// BSIR-DAG: c"\\\\srv\\x.h\00"
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs -- bsd.cpp 2>&1 | FileCheck --check-prefix=BSD %s
// BSD: {{^\\\\}}srv\x.h(5,9): error: use of undeclared identifier 'nope'

// Output that is compiled again keeps the pairs.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /clang:-frewrite-includes -- bs.cpp | FileCheck --check-prefix=BSREW %s
// BSREW: #line 5 "\\\\srv\\x.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Z7 /clang:-save-temps /Fobss.obj -- bsf.cpp
// RUN: FileCheck --check-prefix=BSTEMP %s < bsf.ii
// BSTEMP: # 5 "\\\\srv\\x.h"

// Dependency files (cl has none) keep the names of clang, which follow the
// command line: the nodes of a build file have them.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Z7 /Iinc/ /FIboth.h /clang:-MD /clang:-MFdeps.d -- src/m.cpp
// RUN: FileCheck --check-prefix=DEPS --implicit-check-not=cl-header-names.cpp.tmp %s < deps.d
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Iinc /FIboth.h /clang:-MM -- src/m.cpp | FileCheck --check-prefix=DEPS --implicit-check-not=cl-header-names.cpp.tmp %s
// DEPS-DAG: {{ }}src{{[/\\]}}both.h
// DEPS-DAG: {{ }}src{{[/\\]}}h1.h
// DEPS-DAG: {{ }}src{{[/\\]}}d{{[/\\]}}d2.h
// DEPS-DAG: {{ }}src{{[/\\]}}d{{[/\\]}}d3.h
// DEPS-DAG: {{ }}src{{[/\\]}}d{{[/\\]}}..{{[/\\]}}h4.h
// DEPS-DAG: {{ }}inc{{[/\\]}}i1.h
// DEPS-DAG: {{ }}inc{{[/\\]}}i2.h

// With debug information the include directories are full paths.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Z7 /Iinc/ -- src/m.cpp | FileCheck --check-prefix=DBG %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Zi /I src/../inc -- src/m.cpp | FileCheck --check-prefix=DBG %s
// DBG: main "src/m.cpp"
// DBG: i1 "{{([A-Za-z]:|/).*}}cl-header-names.cpp.tmp{{(\\\\|/)}}inc{{(\\\\|/)}}i1.h"
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Zi /showIncludes /Iinc/ -- src/i.cpp 2>&1 | FileCheck --check-prefix=DBGSHOW %s
// DBGSHOW: Note: including file: {{([A-Za-z]:|/).*}}inc{{[/\\]}}i1.h

// The names are those of the cl rules only.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP /Iinc /clang:-fno-ms-cl-rules -- src/m.cpp | FileCheck --check-prefix=CLANG %s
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
//--- bs.cpp
#line 5 "\\\\srv\\x.h"
l1 __FILE__
#line 5 "q\\\\r\\s\\\\\\t"
l2 __FILE__
//--- bsf.cpp
#line 5 "\\\\srv\\x.h"
const char *f = __FILE__, *b = __builtin_FILE();
//--- bsd.cpp
#line 5 "\\\\srv\\x.h"
int e = nope;
//--- src/m1.cpp
main1 __FILE__
//--- src/both.h
both-src
//--- both.h
both-cwd
//--- src/i.cpp
#include <i1.h>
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
