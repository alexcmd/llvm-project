// REQUIRES: x86-registered-target, system-windows
// CL-HEADER-NAME: the names from a PCH in a dependency file are those without
// the PCH, not absolute ones: Ninja compares them with the names of the build
// file as text. Also in the file of /Yc, written by the compile that uses the
// PCH.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Iinc /Ycp.h /Fpp.pch /Fop.obj /clang:-MD /clang:-MFp.d -- src/p.cpp
// RUN: FileCheck --implicit-check-not=%basename_t.tmp %s < p.d
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Iinc /Yup.h /Fpp.pch /Fou.obj /clang:-MD /clang:-MFu.d -- src/u.cpp
// RUN: FileCheck --implicit-check-not=%basename_t.tmp %s < u.d
// The same if the PCH was made without -MD, with debug information (full names
// of the include directories) and for /FI.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /Iinc /FIp.h /Ycp.h /Fpp.pch /Fop.obj -- src/e.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /Iinc /FIp.h /Yup.h /Fpp.pch /Fou.obj /clang:-MD /clang:-MFu.d -- src/e.cpp
// RUN: FileCheck --implicit-check-not=%basename_t.tmp %s < u.d
// An absolute directory stays.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /I%t\inc /Ycp.h /Fpp.pch /Fop.obj /clang:-MD /clang:-MFp.d -- src/p.cpp
// RUN: FileCheck --check-prefix=ABS %s < p.d
// Another current directory: absolute names.
// RUN: mkdir other && cd other && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /I..\inc /Yup.h /Fp..\p.pch /Fou.obj /clang:-MD /clang:-MF..\o.d -- ..\src\u.cpp && cd ..
// RUN: FileCheck --check-prefix=OTHER %s < o.d

// CHECK-DAG: {{ }}src\{{p|u|e}}.cpp
// CHECK-DAG: {{ }}src\{{(p|..\\src\\p)}}.h
// CHECK-DAG: {{ }}inc\i.h
// CHECK-DAG: {{ }}inc\j.h
// ABS-DAG: {{ }}src\p.h
// ABS-DAG: {{:\\.*}}cl-dependency-names.cpp.tmp\inc\i.h
// OTHER-DAG: {{:\\.*}}cl-dependency-names.cpp.tmp\src\p.h

//--- inc/i.h
#include "j.h"
//--- inc/j.h
#define J 1
//--- src/p.h
#include <i.h>
//--- src/p.cpp
#include "p.h"
//--- src/u.cpp
#include "p.h"
int x = J;
//--- src/e.cpp
int y;
