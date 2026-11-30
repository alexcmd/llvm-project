// REQUIRES: x86-registered-target
// CL-PRAGMA-MESSAGE: no message when scanning, as with cl /scanDependencies.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: clang-scan-deps -format=p1689 -mode=preprocess -- %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c++20 /FIfi.h /Fom.obj m.cpp > out 2>&1
// RUN: FileCheck --implicit-check-not=MSG %s < out
// CHECK: "primary-output": "m.obj"

//--- fi.h
#pragma message("MSG fi")
//--- m.cpp
#pragma message("MSG main")
int x;
