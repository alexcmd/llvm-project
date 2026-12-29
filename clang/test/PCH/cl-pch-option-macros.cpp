// REQUIRES: x86-registered-target
// CL-PREDEF-SET: a precompiled header made with other options, as in cl 14.51:
// a macro or option of the header that the current command line lacks is a
// warning (C4651, C4652) and the current definition counts; some options are an
// error (C2855); what only the current compilation has is not reported.

// RUN: rm -rf %t && split-file %s %t && cd %t

// Macros of the command line.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Ycpre.h /Fpp.pch /Foc.obj /W3 /MD /guard:cf /DA=1 /DB /DGONE= /DKEPT=5 /DSAME /UU -- create.cpp
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /W3 /MD /guard:cf /DA=1 /DB /DGONE= /DKEPT=5 /DSAME /UU /WX /DONLY -- use.cpp | FileCheck --check-prefix=NONE --implicit-check-not=warning: %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /W3 /MD /DA=2 /DB=1 /UKEPT /DSAME /DU=7 -DCHANGED -- use.cpp | FileCheck --check-prefix=MACROS --implicit-check-not=warning: %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /W3 /MD /guard:cf /DA=2 /DB /DGONE= /DKEPT=5 /DSAME /WX -- use.cpp | FileCheck --check-prefix=WERROR %s
// NONE: use.cpp
// MACROS-DAG: warning: '/D_CONTROL_FLOW_GUARD=1' specified for precompiled header but not for current compile
// MACROS-DAG: warning: '/DA=1' specified for precompiled header but not for current compile
// MACROS-DAG: warning: '/DB' specified for precompiled header but not for current compile
// MACROS-DAG: warning: '/DGONE=' specified for precompiled header but not for current compile
// MACROS-DAG: warning: '/DKEPT=5' specified for precompiled header but not for current compile
// WERROR: error: the following warning is treated as an error
// WERROR-NEXT: warning: '/DA=1' specified for precompiled header but not for current compile

// Options that the current command line overrides.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Ycpre.h /Fpp.pch /Foc.obj /W3 /MD /openmp -- create.cpp
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /W4 /MTd /openmp:llvm -DLEVEL=4 -- use.cpp | FileCheck --check-prefix=OPTIONS --implicit-check-not=warning: %s
// OPTIONS: warning: compiler option 'DLL library (/MD)' inconsistent with precompiled header; current command-line option will override that defined in the precompiled header
// OPTIONS-NEXT: warning: compiler option 'Debug static MT library (/MTd)' inconsistent with precompiled header;
// OPTIONS-NEXT: warning: compiler option 'support for OpenMP (/openmp or /openmp:llvm)' inconsistent
// OPTIONS-NEXT: warning: compiler option 'Warning level (/W<n>)' inconsistent
// OPTIONS-NEXT: warning: '/D_DLL' specified for precompiled header but not for current compile
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Ycpre.h /Fpp.pch /Foc.obj /W4 -- create.cpp
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /Wall -DLEVEL=100 -- use.cpp | FileCheck --check-prefix=WALL --implicit-check-not="Warning level" %s
// WALL: warning: compiler option 'All warnings enabled (/Wall)' inconsistent

// Errors.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Ycpre.h /Fpp.pch /Foc.obj -- create.cpp
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /Zc:preprocessor -- use.cpp | FileCheck -DOPTION=/Zc:preprocessor --check-prefix=ERROR %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /Zc:threadSafeInit- -- use.cpp | FileCheck -DOPTION=/Zc:threadSafeInit --check-prefix=ERROR %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /sdl -- use.cpp | FileCheck -DOPTION=/sdl --check-prefix=ERROR %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /Za -- use.cpp | FileCheck -DOPTION=/Zc:referenceBinding --check-prefix=ERROR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Ycpre.h /Fpp.pch /Foc.obj /Zc:preprocessor /sdl -- create.cpp
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /sdl -- use.cpp | FileCheck -DOPTION=/Zc:preprocessor --check-prefix=ERROR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Yupre.h /Fpp.pch /Fou.obj /Zc:preprocessor /sdl /WX -- use.cpp
// ERROR: error: command-line option '[[OPTION]]' inconsistent with precompiled header

//--- pre.h
inline int pre() { return 1; }
//--- create.cpp
#include "pre.h"
//--- use.cpp
#include "pre.h"
int x = pre();
#ifdef CHANGED
static_assert(A == 2 && B == 1 && KEPT == 5 && SAME == 1 && U == 7, "");
#ifndef GONE
#error GONE is a macro of the header
#endif
#endif
#ifdef LEVEL
static_assert(_MSVC_WARNING_LEVEL == LEVEL, "");
#endif
