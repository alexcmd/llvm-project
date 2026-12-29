// CL-IFC-LOOKUP: cl 19.51 reads a module imported without /reference from
// <module>.ifc ('-' before a partition, "a.b.ifc" for a.b) in the current
// directory, then from each /ifcSearchDir in order; the first found wins and
// /reference wins over both. Not searched: the source's directory, /I, the
// /ifcOutput or /Fo directory.

// RUN: rm -rf %t && split-file %s %t && mkdir -p %t/d %t/e %t/sub %t/od

// The driver passes the lookup to cc1: current directory first.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /ifcSearchDir d /ifcSearchDire -### -- use_f1.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=DRV
// DRV: "-cc1"
// DRV-SAME: "-fprebuilt-module-extension=ifc" "-fprebuilt-module-path=." "-fprebuilt-module-path=d" "-fprebuilt-module-path=e"

// Interfaces: m exporting f1 in the current directory, f2 in d, f3 in e; a
// partition m:p and a dotted name a.b in the current directory.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- m1.ixx
// RUN: cd %t/d && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- %t/m2.ixx
// RUN: cd %t/e && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- %t/m3.ixx
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- part.ixx ab.ixx
// RUN: ls %t/m.ifc %t/d/m.ifc %t/e/m.ifc %t/m-p.ifc %t/a.b.ifc

// Current directory.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- use_f1.cpp
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- impl.cpp
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- use_ab.cpp
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /ifcOutput od/ -- prim.ixx
// A source elsewhere still reads the current directory's m.ifc.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /Fosub/ -- sub/use_f1.cpp
// The current directory wins over /ifcSearchDir.
// RUN: cd %t && not %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -fno-ms-cl-diagnostics /ifcSearchDir d -- use_f2.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOF2
// NOF2: use of undeclared identifier 'f2'

// /ifcSearchDir: the first directory that has the file wins.
// RUN: cd %t/sub && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /ifcSearchDir ../d /ifcSearchDir ../e -- %t/use_f2.cpp
// RUN: cd %t/sub && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /ifcSearchDir%t/d/ -- %t/use_f2.cpp
// RUN: cd %t/sub && not %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -fno-ms-cl-diagnostics /ifcSearchDir ../d /ifcSearchDir ../e -- %t/use_f3.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOF3
// NOF3: use of undeclared identifier 'f3'

// Not found: the source's directory, /I, /ifcOutput and /Fo directories.
// RUN: cd %t/sub && not %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -fno-ms-cl-diagnostics /I.. /ifcOutput ../ /Fo../ -- %t/use_f1.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOTFOUND
// NOTFOUND: module 'm' not found

// /reference wins over the current directory.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /reference m=d/m.ifc -- use_f2.cpp

//--- m1.ixx
export module m;
export int f1() { return 1; }

//--- m2.ixx
export module m;
export int f2() { return 2; }

//--- m3.ixx
export module m;
export int f3() { return 3; }

//--- part.ixx
export module m:p;
export int fp() { return 4; }

//--- ab.ixx
export module a.b;
export int fab() { return 5; }

//--- prim.ixx
export module m;
export import :p;

//--- impl.cpp
module m;
int g() { return f1(); }

//--- use_f1.cpp
import m;
int main() { return f1(); }

//--- sub/use_f1.cpp
import m;
int main() { return f1(); }

//--- use_f2.cpp
import m;
int main() { return f2(); }

//--- use_f3.cpp
import m;
int main() { return f3(); }

//--- use_ab.cpp
import a.b;
int main() { return fab(); }
