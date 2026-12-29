// CL-HEADER-UNITS front end, in MS mode as cl 19.51 does it (probes: openrt
// F145). Driver command lines: test/Driver/cl-header-units.cpp; workflow:
// cl-header-units.cpp.
//
// 1. Non-inline external definitions in a header unit are accepted; they and
//    their dynamic initializers are emitted only in the header unit's object
//    (the -x pcm compile, cl /exportHeader /Fo); importers reference them.
// 2. A header unit that is loaded (/headerUnit) but not imported does not
//    make its headers count as included: #include stays textual, #pragma once
//    or not, for its own header and the headers it includes. Once it is
//    imported, its #pragma once state applies.
// 3. Language option mismatches cl lets through (warning C5050 or silently)
//    load the header unit; /Zp, /vd and OpenMP-in-the-module stay errors.

// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir out

// --- 1, cc1: the definitions are in the header unit's object only.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-compatibility \
// RUN:   -fms-extensions -Wno-experimental-header-units -emit-header-unit \
// RUN:   -xc++-user-header d.h -o d.pcm
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-compatibility \
// RUN:   -fms-extensions -emit-llvm d.pcm -o - | FileCheck %s --check-prefix=HU
// HU-DAG: @"?gv@@3HA" = dso_local global i32 7
// HU-DAG: @"?dyn@@3HA" = dso_local global i32 0
// HU-DAG: @"?sm@S@@2HA" = dso_local global i32 5
// HU-DAG: @llvm.global_ctors = appending global
// HU-DAG: define dso_local noundef i32 @"?gf@@YAHXZ"()
// HU-DAG: define dso_local noundef i32 @"?mf@S@@QEAAHXZ"(
// HU-DAG: define dso_local {{.*}}i32 @cfun()
// HU-DAG: call noundef i32 @"?ext@@YAHXZ"()
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-compatibility \
// RUN:   -fms-extensions -Wno-experimental-header-units -fmodule-file=d.pcm \
// RUN:   -emit-llvm ud.cpp -o - | FileCheck %s --check-prefix=USE \
// RUN:   --implicit-check-not=?ext@@YAHXZ --implicit-check-not=global_ctors \
// RUN:   --implicit-check-not="define {{.*}}?gf@@YAHXZ"
// USE-DAG: @"?gv@@3HA" = external {{.*}}global i32
// USE-DAG: @"?dyn@@3HA" = external {{.*}}global i32
// USE-DAG: declare {{.*}} @"?gf@@YAHXZ"()
// USE-DAG: declare {{.*}} @cfun()

// --- 1, cl options: /exportHeader /Fo writes them, the importer has none.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /exportHeader /headerName:quote d.h /Foout/
// RUN: llvm-nm out/d.obj | FileCheck %s --check-prefix=OBJ
// OBJ-DAG: T ?gf@@YAHXZ
// OBJ-DAG: T ?mf@S@@QEAAHXZ
// OBJ-DAG: T cfun
// OBJ-DAG: D ?gv@@3HA
// OBJ-DAG: {{[BD]}} ?dyn@@3HA
// OBJ-DAG: D ?sm@S@@2HA
// OBJ-DAG: U ?ext@@YAHXZ
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /headerUnit:quote d.h=d.h.ifc ud.cpp /Foout/ud.obj
// RUN: llvm-nm out/ud.obj | FileCheck %s --check-prefix=OBJUSE \
// RUN:   --implicit-check-not=?ext@@YAHXZ --implicit-check-not="T ?gf@@YAHXZ"
// OBJUSE-DAG: U ?gf@@YAHXZ
// OBJUSE-DAG: U ?gv@@3HA
// OBJUSE-DAG: U ?dyn@@3HA
// OBJUSE-DAG: U ?mf@S@@QEAAHXZ
// OBJUSE-DAG: U cfun

// --- 2: m.h (#pragma once) includes n.h (#pragma once); built with /DMODE,
// so v == 2 is the header unit and v == 9 a textual include.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /exportHeader /Isub /headerName:quote m.h /DMODE
// Loaded, not imported: textual, twice is once, n.h too (fails before:
// "declaration of 'S' must be imported").
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit:quote m.h=m.h.ifc inc.cpp /Foout/inc.obj
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit:quote m.h=m.h.ifc incn.cpp /Foout/incn.obj
// Imported, then #include: the header unit's #pragma once state applies.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit:quote m.h=m.h.ifc impinc.cpp /Foout/impinc.obj
// /translateInclude: the #include is the import; n.h is then skipped.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /translateInclude /headerUnit:quote m.h=m.h.ifc tr.cpp \
// RUN:   /Foout/tr.obj

// --- 3: option mismatches between the header unit and the importer.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /ifcOutput eh.ifc
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 \
// RUN:   /c /headerUnit:quote e.h=eh.ifc ue.cpp /Foout/ue1.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EH
// EH: warning: possible incompatible environment while importing module file '{{.*}}eh.ifc': exception handling (_CPPUNWIND) differs from the current compilation
// EH-NOT: warning:
// EH-NOT: error:
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 \
// RUN:   /exportHeader /headerName:quote e.h /ifcOutput noeh.ifc
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote e.h=noeh.ifc ue.cpp /Foout/ue2.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EH

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /GR- /ifcOutput gr.ifc
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote e.h=gr.ifc ue.cpp /Foout/ue3.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=GR
// GR: warning: {{.*}}'{{.*}}gr.ifc': run-time type information (_CPPRTTI) differs

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /std:c++latest /ifcOutput std.ifc
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote e.h=std.ifc ue.cpp /Foout/ue4.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=STD
// STD:     warning: {{.*}}C++ language version differs
// STD-NOT: warning: {{.*}}C++ language version differs

// Silent in cl: /Zc:wchar_t-, /Zc:char8_t-, /GS-, /Zc:sizedDealloc-.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /Zc:wchar_t- /Zc:char8_t- /GS- \
// RUN:   /Zc:sizedDealloc- /ifcOutput zc.ifc
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /headerUnit:quote e.h=zc.ifc ue.cpp /Foout/ue5.obj

// OpenMP off in the header unit, on in the importer: a warning.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /openmp /headerUnit:quote e.h=noeh.ifc ue.cpp /Foout/ue6.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OMP
// OMP: warning: {{.*}}OpenMP (_OPENMP) differs

// Still errors: /Zp (record layout), OpenMP on in the header unit only.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /Zp1 /ifcOutput zp.ifc
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote e.h=zp.ifc ue.cpp /Foout/ue7.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=ZP
// ZP: error: default struct packing maximum alignment differs
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /exportHeader /headerName:quote e.h /openmp /ifcOutput omp.ifc
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote e.h=omp.ifc ue.cpp /Foout/ue8.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OMPERR
// OMPERR: error: OpenMP support and version of OpenMP {{.*}} differs

// --- 4: a header found in a system directory (/imsvc, INCLUDE) is a system
// header, as for #include: cl /WX /exportHeader /headerName:angle vector
// builds; the same text found on /I keeps its warnings.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /imsvc sys /exportHeader /headerName:angle w.h /ifcOutput w-sys.ifc
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /WX /Isys /exportHeader /headerName:angle w.h /ifcOutput w-usr.ifc \
// RUN:   2>&1 | FileCheck %s --check-prefix=WUSR
// WUSR: warning: declaring overloaded 'operator()' as 'static' is a C++23 extension

//--- d.h
#pragma once
int ext();
int gv = 7;
int dyn = ext();
static int sv = 3;
static int sf() { return sv; }
int gf() { return gv + sf(); }
struct S { static int sm; int mf(); };
int S::sm = 5;
int S::mf() { return sm; }
extern "C" int cfun() { return 1; }

//--- ud.cpp
import "d.h";
int main() { S s; return gf() + gv + dyn + s.mf() + cfun(); }

//--- sub/n.h
#pragma once
inline int n() { return 1; }
struct N { int b; };

//--- sub/m.h
#pragma once
#include "n.h"
#ifdef MODE
constexpr int v = 2;
#else
constexpr int v = 9;
#endif
struct S { int a; };

//--- inc.cpp
#include "m.h"
#include "m.h"
#include "n.h"
static_assert(v == 9);
int main() { S s{0}; N t{0}; return n() + s.a + t.b - 1; }

//--- incn.cpp
#include "n.h"
#include "n.h"
int main() { N t{0}; return n() + t.b - 1; }

//--- impinc.cpp
import "m.h";
#include "m.h"
#include "n.h"
static_assert(v == 2);
int main() { S s{0}; N t{0}; return n() + s.a + t.b - 1; }

//--- tr.cpp
#include "m.h"
#include "n.h"
static_assert(v == 2);
int main() { S s{0}; N t{0}; return n() + s.a + t.b - 1; }

//--- e.h
#pragma once
inline int e(int x) {
#ifdef _CPPUNWIND
  try {
    if (x)
      throw x;
  } catch (int i) {
    return i;
  }
#endif
  return 0;
}

//--- ue.cpp
import "e.h";
int main() { return e(0); }

//--- sys/w.h
#pragma once
struct W { static int operator()(int x) { return x; } };
