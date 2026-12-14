// CL-HEADER-UNITS end to end with the cl options (cl 19.51 workflow):
// /exportHeader builds m.h.ifc (and with /Fo an object), /headerUnit makes
// `import "m.h";` use it, /translateInclude turns `#include "m.h"` into that
// import. The header unit is built with /DMODE and the importers are not, so
// v == 2 shows the header unit was used, v == 9 a textual include.
// Driver command lines: test/Driver/cl-header-units.cpp.

// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir out

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /exportHeader /Isub /headerName:quote m.h /DMODE /Foout/
// RUN: ls m.h.ifc out/m.obj
// RUN: not ls m.pcm out/m.h.obj

// import "m.h": the header unit, no experimental-phase warning (/WX).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit:quote m.h=m.h.ifc im.cpp /Foout/im.obj
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit sub/m.h=m.h.ifc im.cpp /Foout/im2.obj

// /translateInclude: the #include is the import, its initializer is run.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /translateInclude /headerUnit:quote m.h=m.h.ifc tr.cpp \
// RUN:   /Foout/tr.obj
// RUN: llvm-nm out/tr.obj | FileCheck %s --check-prefix=INIT
// INIT: U ?ext_init@@YAHXZ

// Without /translateInclude the #include stays textual: v == 9.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 \
// RUN:   /EHsc /c /Isub tr.cpp /Foout/tr2.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TEXTUAL
// TEXTUAL: static assertion failed

// No /headerUnit for the import: an error (cl: C7612, exit 2).
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 \
// RUN:   /EHsc /c /Isub im.cpp /Foout/im3.obj

// Angle brackets and /ifcOutput <dir>.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /exportHeader /Isub /headerName:angle m.h /DMODE /ifcOutput out/
// RUN: ls out/m.h.ifc
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /Isub /headerUnit:angle m.h=out/m.h.ifc ima.cpp /Foout/ima.obj

//--- sub/m.h
#pragma once
int ext_init();
static int si = ext_init();
#ifdef MODE
constexpr int v = 2;
#else
constexpr int v = 9;
#endif
#define HU_MACRO 40
inline int h() { return v + HU_MACRO; }

//--- im.cpp
import "m.h";
static_assert(v == 2 && HU_MACRO == 40);
int main() { return h() - 42; }

//--- ima.cpp
import <m.h>;
static_assert(v == 2 && HU_MACRO == 40);
int main() { return h() - 42; }

//--- tr.cpp
#include "m.h"
static_assert(v == 2 && HU_MACRO == 40);
int main() { return h() - 42; }
