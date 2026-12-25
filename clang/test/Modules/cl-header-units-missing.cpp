// CL-HEADER-UNITS: /headerUnit names a module file that is missing or is not
// one. cl 14.51 (observed) compiles: the header unit is an error (C7612) only
// where the header is imported, or included with /translateInclude, and the
// compile goes on behind it.

// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir out

// Not used: silent, with an object.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /headerUnit:quote hu.h=missing.ifc \
// RUN:   /headerUnit:angle hu.h=bad.ifc /headerUnit hu.h=missing2.ifc \
// RUN:   plain.cpp /Foout/plain.obj
// RUN: ls out/plain.obj

// An #include without /translateInclude is textual.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /headerUnit:quote hu.h=missing.ifc /DTEXTUAL_OK inc.cpp \
// RUN:   /Foout/inc.obj
// RUN: ls out/inc.obj

// Imported: an error at each import, and the rest is compiled.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote hu.h=missing.ifc imp.cpp /Foout/imp.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IMP
// IMP-NOT: fatal
// IMP:     imp.cpp(1{{.*}}error{{.*}}hu.h{{.*}}not known to be a header unit
// IMP:     imp.cpp(2{{.*}}error{{.*}}hu.h{{.*}}not known to be a header unit
// IMP:     behind the imports
// IMP-NOT: fatal

// /translateInclude: the #include is an import, not a textual include. The
// header is named by name or as a file.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /translateInclude /headerUnit:quote hu.h=missing.ifc inc.cpp \
// RUN:   /Foout/tr.obj 2>&1 | FileCheck %s --check-prefix=TR
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /translateInclude /headerUnit hu.h=bad.ifc inc.cpp \
// RUN:   /Foout/tr.obj 2>&1 | FileCheck %s --check-prefix=TR
// TR-NOT: fatal
// TR:     inc.cpp(1{{.*}}error{{.*}}hu.h{{.*}}not known to be a header unit
// TR-NOT: included textually

// /E, /EP and /P print the import and do not need the header unit.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EP \
// RUN:   -- imp.cpp 2>%t/ep.err | FileCheck %s --check-prefix=EP
// RUN: FileCheck %s --check-prefix=EP-ERR --allow-empty --input-file=%t/ep.err
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /P \
// RUN:   /Fiimp.i -- imp.cpp
// RUN: FileCheck %s --check-prefix=EP --input-file=imp.i
// EP-COUNT-2: import "hu.h";
// EP: static_assert
// EP-ERR-NOT: error

// A value without a header or without a file: C5210, ignored.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit:quote hu.h /headerUnit:quote hu.h= plain.cpp \
// RUN:   /Foout/ref.obj 2>&1 | FileCheck %s --check-prefix=REF
// REF: plain.cpp{{.*}}warning{{.*}}header unit reference 'hu.h' has no
// REF: plain.cpp{{.*}}warning{{.*}}header unit reference 'hu.h=' has no
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /wd5210 /c /headerUnit:quote hu.h plain.cpp /Foout/ref2.obj

// /headerUnit <path>: C5058 if the header does not exist. Not for a name.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc \
// RUN:   /c /headerUnit nofile.h=missing.ifc plain.cpp /Foout/file.obj 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOHDR
// NOHDR: plain.cpp{{.*}}warning{{.*}}'nofile.h' of header unit 'missing.ifc' not found
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /wd5058 /c /headerUnit nofile.h=missing.ifc plain.cpp /Foout/file2.obj
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /EHsc /WX \
// RUN:   /c /headerUnit:quote nofile.h=missing.ifc plain.cpp /Foout/file3.obj

// The whole value goes to the front end.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /c -### \
// RUN:   /headerUnit:quote hu.h=a.ifc /headerUnit hu.h=b.ifc plain.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CC1
// CC1: "-fms-header-unit=name:hu.h=a.ifc" "-fms-header-unit=file:hu.h=b.ifc" "-fmodule-file=a.ifc" "-fmodule-file=b.ifc"

//--- hu.h
#pragma once
#ifndef TEXTUAL_OK
#error included textually
#endif
inline int h() { return 2; }

//--- bad.ifc
this is no module file

//--- plain.cpp
int plain() { return 0; }

//--- inc.cpp
#include "hu.h"
int inc() { return 0; }

//--- imp.cpp
import "hu.h";
import "hu.h";
static_assert(sizeof(int) == 1, "behind the imports");
