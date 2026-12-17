// CL-HEADER-UNITS: the cl options for C++20 header units. Observed with cl
// 19.51: /exportHeader builds every source as a header unit, compile only;
// after /headerName:quote the header is looked up as #include "name" would
// be, after /headerName:angle as #include <name>, else it is a path. The
// result is <header file name>.ifc in the current directory (sub/m.h gives
// m.h.ifc), in the /ifcOutput directory, or /ifcOutput <file>; an object only
// with /Fo (<dir>\<header stem>.obj). /headerUnit:quote <name>=<ifc>,
// /headerUnit:angle <name>=<ifc> and /headerUnit <path>=<ifc> name a built
// header unit for an import; /translateInclude makes an #include of such a
// header an import. The file is clang's header unit; only the options
// follow cl. End to end: test/Modules/cl-header-units.cpp.

// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir out

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=QUOTE
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /exportHeader /headerName:quote hu.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=QUOTE
// QUOTE-NOT:  {{warning(:| D9)}}
// QUOTE:      "-cc1"
// QUOTE-SAME: "-emit-header-unit"
// QUOTE-SAME: "-Wno-experimental-header-units"
// QUOTE-SAME: "-o" "hu.h.ifc" "-x" "c++-user-header" "hu.h"
// QUOTE-NOT:  "-cc1"
// QUOTE-NOT:  link

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:angle ang.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=ANGLE
// ANGLE: "-o" "ang.h.ifc" "-x" "c++-system-header" "ang.h"

// A path; the .ifc is named after the file name, in the current directory.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader sub/m.h 2>&1 | FileCheck %s --check-prefix=PATH
// PATH: "-o" "m.h.ifc" "-x" "c++-header-unit-header" "sub/m.h"

// A name without a known extension is a header too (cl 19.51:
// /exportHeader /headerName:angle vector writes vector.ifc, /exportHeader qh
// writes qh.ifc); an STL header unit is built this way.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:angle vector /Foout/ 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOEXT
// NOEXT-NOT:  {{warning(:| D9)}}
// NOEXT:      "-o" "vector.ifc" "-x" "c++-system-header" "vector"
// NOEXT:      "-o" "out{{/|\\\\}}vector.obj" "-x" "pcm" "vector.ifc"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader qh 2>&1 | FileCheck %s --check-prefix=NOEXTPATH
// NOEXTPATH-NOT: {{warning(:| D9)}}
// NOEXTPATH:     "-o" "qh.ifc" "-x" "c++-header-unit-header" "qh"

// So is an object file (cl 19.51: o.obj.ifc).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader o.obj 2>&1 | FileCheck %s --check-prefix=OBJHDR
// OBJHDR: "-o" "o.obj.ifc" "-x" "c++-header-unit-header" "o.obj"

// The object is named after the stem of the header, whatever its extension.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader uh.xyz /Fo 2>&1 | FileCheck %s --check-prefix=XYZ
// XYZ: "-o" "uh.xyz.ifc"
// XYZ: "-o" "uh.obj" "-x" "pcm" "uh.xyz.ifc"

// Two headers; /headerName applies to every later input up to the next
// /headerName (cl 19.51: /exportHeader /Iinc /headerName:angle a.h b.h finds
// both on the include path).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:angle ang.h hu.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TWO
// TWO: "-o" "ang.h.ifc" "-x" "c++-system-header" "ang.h"
// TWO: "-o" "hu.h.ifc" "-x" "c++-system-header" "hu.h"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader sub/m.h /headerName:angle ang.h /headerName:quote hu.h \
// RUN:   2>&1 | FileCheck %s --check-prefix=TWO2
// TWO2: "-o" "m.h.ifc" "-x" "c++-header-unit-header" "sub/m.h"
// TWO2: "-o" "ang.h.ifc" "-x" "c++-system-header" "ang.h"
// TWO2: "-o" "hu.h.ifc" "-x" "c++-user-header" "hu.h"

// Without /exportHeader, every input after /headerName:quote|angle is a C++
// source named by its path, whatever its extension and /TC (cl 19.51:
// /c /headerName:quote d.h gives d.obj; /headerName:quote /TC c.h compiles
// C++); earlier inputs are untouched; another value is D9002 and no effect.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /headerName:quote hu.h 2>&1 | FileCheck %s --check-prefix=HNSRC
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /TC /headerName:angle hu.h 2>&1 | FileCheck %s --check-prefix=HNSRC
// HNSRC-NOT:  {{warning(:| D9)}}
// HNSRC:      "-cc1"
// HNSRC-SAME: "-emit-obj"
// HNSRC-SAME: "-o" "hu.obj"
// HNSRC-SAME: "-x" "c++" "hu.h"
// HNSRC-NOT:  "-cc1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   t.c /headerName:quote hu.h sub/m.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=HNLATER
// HNLATER: "-x" "c" "t.c"
// HNLATER: "-x" "c++" "hu.h"
// HNLATER: "-x" "c++" "sub/m.h"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /headerName:foo t.c 2>&1 | FileCheck %s --check-prefix=HNBAD
// HNBAD: D9002 {{.*}}'/headerName:foo'
// HNBAD: "-x" "c" "t.c"

// cl: D9002 for another /headerName value, the header is a path.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:foo hu.h 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BADNAME
// BADNAME: D9002 {{.*}}'/headerName:foo'
// BADNAME: "-o" "hu.h.ifc" "-x" "c++-header-unit-header" "hu.h"

// /ifcOutput: a directory (with or without the separator) or a file.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h /ifcOutput out/ 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IFCDIR
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h /ifcOutput out 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IFCDIR
// IFCDIR: "-o" "out{{/|\\\\}}hu.h.ifc" "-x" "c++-user-header" "hu.h"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h /ifcOutput out/y.ifc 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IFCFILE
// IFCFILE: "-o" "out/y.ifc" "-x" "c++-user-header" "hu.h"

// /Fo: an object too, compiled from the header unit.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h /Foout/ 2>&1 \
// RUN:   | FileCheck %s --check-prefix=FODIR
// FODIR:      "-emit-header-unit"
// FODIR-SAME: "-o" "hu.h.ifc" "-x" "c++-user-header" "hu.h"
// FODIR:      "-cc1"
// FODIR-SAME: "-emit-obj"
// FODIR-SAME: "-o" "out{{/|\\\\}}hu.obj" "-x" "pcm" "hu.h.ifc"
// FODIR-NOT:  link
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 -### \
// RUN:   /exportHeader /headerName:quote hu.h /Foout/x.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=FOFILE
// FOFILE: "-o" "out/x.obj" "-x" "pcm" "hu.h.ifc"

// Importers: only the .ifc is passed; the experimental warning is off.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /headerUnit:quote hu.h=hu.h.ifc /headerUnit:angle ang.h=out/a.ifc \
// RUN:   /headerUnit sub/m.h=m.h.ifc use.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=USE
// USE-NOT:  {{warning(:| D9)}}
// USE:      "-fmodule-file=hu.h.ifc" "-fmodule-file=out/a.ifc" "-fmodule-file=m.h.ifc"
// USE-NOT:  "-fms-translate-include"
// USE-SAME: "-Wno-experimental-header-units"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /translateInclude /headerUnit:quote hu.h=hu.h.ifc use.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TR
// TR-NOT:  {{warning(:| D9)}}
// TR:      "-fmodule-file=hu.h.ifc" "-fms-translate-include"

// A C source takes none of them, silently.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### \
// RUN:   /translateInclude /headerUnit:quote hu.h=hu.h.ifc t.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CSRC
// CSRC-NOT: {{warning(:| D9)}}
// CSRC-NOT: "-fmodule-file=
// CSRC-NOT: "-fms-translate-include"
// CSRC-NOT: "-Wno-experimental-header-units"

//--- hu.h
#pragma once
inline int h() { return 2; }

//--- sub/m.h
#pragma once
inline int m() { return 3; }

//--- qh
#pragma once
inline int q() { return 4; }

//--- use.cpp
import "hu.h";
int main() { return h(); }

//--- t.c
int f(void) { return 0; }

//--- o.obj
int o;

//--- uh.xyz
int uh;
