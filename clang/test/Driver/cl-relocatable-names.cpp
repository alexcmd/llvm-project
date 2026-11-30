// REQUIRES: x86-registered-target
// CL-HEADER-NAME: -ffile-compilation-dir= and -fdebug-compilation-dir= (not in
// cl) ask for objects that do not depend on the build directory: no full header
// names then (eighth review, S2).

// RUN: rm -rf %t && mkdir %t && split-file %s %t/a && split-file %s %t/b
// RUN: cd %t/a && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /Z7 /Brepro -ffile-compilation-dir=. /I inc /Fom.obj -- src/m.cpp
// RUN: cd %t/b && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /Z7 /Brepro -ffile-compilation-dir=. /I inc /Fom.obj -- src/m.cpp
// RUN: cmp %t/a/m.obj %t/b/m.obj
// RUN: cd %t/a && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /ZI /Brepro -fdebug-compilation-dir=. /I inc /Fom.obj -- src/m.cpp
// RUN: cd %t/b && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /ZI /Brepro -fdebug-compilation-dir=. /I inc /Fom.obj -- src/m.cpp
// RUN: cmp %t/a/m.obj %t/b/m.obj
// RUN: cd %t/a && not grep -i "cl-relocatable-names.cpp.tmp" m.obj

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Z7 -fdebug-compilation-dir=. -### -- %s 2>&1 | FileCheck --check-prefix=REL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /ZI /clang:-ffile-compilation-dir=. -### -- %s 2>&1 | FileCheck --check-prefix=REL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /ZI -### -- %s 2>&1 | FileCheck --check-prefix=FULL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /FC -ffile-compilation-dir=. -### -- %s 2>&1 | FileCheck --check-prefix=FC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -fdebug-compilation-dir=. -fprofile-instr-generate -fcoverage-mapping -### -- %s 2>&1 | FileCheck --check-prefix=COV %s
// REL-NOT: "-fcoverage-compilation-dir={{([A-Za-z]:|/)}}
// REL-NOT: "-fms-full-paths"
// REL-NOT: "-fms-full-include-dirs"
// REL: "-fno-ms-full-header-names"
// FULL: "-fms-full-paths" "-fms-full-include-dirs"
// FULL-NOT: "-fno-ms-full-header-names"
// FC: "-fms-full-paths" "-fno-ms-full-header-names"
// COV: "-fcoverage-compilation-dir={{([A-Za-z]:|/)}}

//--- src/m.cpp
#include "h.h"
#include <i.h>
extern "C" void sink(const char *...);
int main() { sink(h(), hb(), i(), __FILE__); }
//--- src/h.h
__declspec(noinline) inline const char *h() { return __FILE__; }
inline const char *hb() { return __builtin_FILE(); }
//--- inc/i.h
inline const char *i() { return __FILE__; }
