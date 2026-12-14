// CL-SOURCE-DEPENDENCIES: the module fields of cl /sourceDependencies (Version
// 1.2) and /sourceDependencies:directives (Version 1.1), as cl 19.51 writes
// them (MSBuild reads them).
// - ProvidedModule: the module of an interface, interface partition or
//   implementation partition unit; "" for an implementation unit and a plain TU.
// - ImportedModules: [{Name, BMI}], the direct imports in source order, each
//   once; an implementation unit lists its own module first. BMI is the full
//   path of the module file read.
// - ImportedHeaderUnits: [{Header, BMI}], always present.
// - A scan (/scanDependencies) lists no import.
// - :directives only scans (no object, no ifc): names as written, repeats kept,
//   no Includes.

// RUN: rm -rf %t && split-file %s %t && mkdir -p %t/sub %t/dd

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies plain.json -- plain.cpp
// RUN: FileCheck %s --check-prefix=PLAIN --input-file=%t/plain.json
// PLAIN:      "Version": "1.2",
// PLAIN-NEXT: "Data": {
// PLAIN-NEXT:   "Source": "{{.*}}plain.cpp",
// PLAIN-NEXT:   "ProvidedModule": "",
// PLAIN-NEXT:   "Includes": [
// PLAIN-NEXT:     "{{.*}}inc.h"
// PLAIN-NEXT:   ],
// PLAIN-NEXT:   "ImportedModules": [],
// PLAIN-NEXT:   "ImportedHeaderUnits": []
// PLAIN-NEXT: }

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies n.json -- n.ixx
// RUN: FileCheck %s --check-prefix=N --input-file=%t/n.json
// N:      "ProvidedModule": "n",
// N-NEXT: "Includes": [],
// N-NEXT: "ImportedModules": [],
// N-NEXT: "ImportedHeaderUnits": []

// An interface with a global module fragment that imports n.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies m.json -- m.ixx
// RUN: FileCheck %s --check-prefix=M --input-file=%t/m.json
// M:      "ProvidedModule": "m",
// M-NEXT: "Includes": [
// M-NEXT:   "{{.*}}inc.h"
// M-NEXT: ],
// M-NEXT: "ImportedModules": [
// M-NEXT:   {
// M-NEXT:     "Name": "n",
// M-NEXT:     "BMI": "{{.*}}\\n.ifc"
// M-NEXT:   }
// M-NEXT: ],
// M-NEXT: "ImportedHeaderUnits": []

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies part.json -- part.ixx
// RUN: FileCheck %s --check-prefix=PART --input-file=%t/part.json
// PART: "ProvidedModule": "m:part",

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /internalPartition /sourceDependencies implpart.json -- implpart.cpp
// RUN: FileCheck %s --check-prefix=IMPLPART --input-file=%t/implpart.json
// IMPLPART:      "ProvidedModule": "m:impl",
// IMPLPART-NEXT: "Includes": [],
// IMPLPART-NEXT: "ImportedModules": [],

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies impl.json -- impl.cpp
// RUN: FileCheck %s --check-prefix=IMPL --input-file=%t/impl.json
// IMPL:      "ProvidedModule": "",
// IMPL-NEXT: "Includes": [],
// IMPL-NEXT: "ImportedModules": [
// IMPL-NEXT:   {
// IMPL-NEXT:     "Name": "m",
// IMPL-NEXT:     "BMI": "{{.*}}\\m.ifc"
// IMPL-NEXT:   },
// IMPL-NEXT:   {
// IMPL-NEXT:     "Name": "n",
// IMPL-NEXT:     "BMI": "{{.*}}\\n.ifc"
// IMPL-NEXT:   }
// IMPL-NEXT: ],

// Direct imports only (not n through m), each once.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies use.json -- use.cpp
// RUN: FileCheck %s --check-prefix=USE --input-file=%t/use.json
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies use1.json -- use1.cpp
// RUN: FileCheck %s --check-prefix=USE1 --input-file=%t/use1.json
// USE:      "ImportedModules": [
// USE-NEXT:   {
// USE-NEXT:     "Name": "m",
// USE-NEXT:     "BMI": "{{.*}}\\m.ifc"
// USE-NEXT:   },
// USE-NEXT:   {
// USE-NEXT:     "Name": "n",
// USE-NEXT:     "BMI": "{{.*}}\\n.ifc"
// USE-NEXT:   }
// USE-NEXT: ],
// USE1:      "ImportedModules": [
// USE1-NEXT:   {
// USE1-NEXT:     "Name": "m",
// USE1-NEXT:     "BMI": "{{.*}}\\m.ifc"
// USE1-NEXT:   }
// USE1-NEXT: ],

// BMI: a relative /reference made absolute, '..' removed.
// RUN: cd %t/sub && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c -- %t/n2.ixx
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /reference n2=sub/../sub/n2.ifc /sourceDependencies ref.json -- use2.cpp
// RUN: FileCheck %s --check-prefix=REF --input-file=%t/ref.json
// REF:      "Name": "n2",
// REF-NEXT: "BMI": "{{.*[^.]}}\\sub\\n2.ifc"
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /ifcSearchDir sub /sourceDependencies sdir.json -- use2.cpp
// RUN: FileCheck %s --check-prefix=REF --input-file=%t/sdir.json

// A scan reads no module file: imports are not listed, the provided module is.
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /scanDependencies scan.ddi /sourceDependencies scan.json -- m.ixx
// RUN: FileCheck %s --check-prefix=SCAN --input-file=%t/scan.json
// SCAN:      "ProvidedModule": "m",
// SCAN-NEXT: "Includes": [
// SCAN-NEXT:   "{{.*}}inc.h"
// SCAN-NEXT: ],
// SCAN-NEXT: "ImportedModules": [],
// SCAN-NEXT: "ImportedHeaderUnits": []

// /sourceDependencies:directives: scan only, Version 1.1, repeats kept.
// RUN: rm -rf %t/dir && mkdir %t/dir && cp %t/use.cpp %t/q.ixx %t/impl.cpp %t/c.c %t/inc.h %t/dir/
// RUN: cd %t/dir && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /sourceDependencies:directives d_use.json -- use.cpp
// RUN: cd %t/dir && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies:directives d_q.json -- q.ixx
// RUN: cd %t/dir && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies:directives d_impl.json -- impl.cpp
// RUN: cd %t/dir && %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 /c /sourceDependencies:directives ../dd/ -- use.cpp
// RUN: cd %t/dir && %clang_cl --target=x86_64-pc-windows-msvc /c /sourceDependencies:directives d_c.json -- c.c
// RUN: cd %t/dir && ls | FileCheck %s --check-prefix=DLS --implicit-check-not=.obj \
// RUN:   --implicit-check-not=.ifc --implicit-check-not=.exe --implicit-check-not=d_c.json
// DLS: d_q.json
// RUN: FileCheck %s --check-prefix=DUSE --input-file=%t/dir/d_use.json
// RUN: FileCheck %s --check-prefix=DUSE --input-file=%t/dd/use.cpp.module.json
// RUN: FileCheck %s --check-prefix=DQ --input-file=%t/dir/d_q.json
// RUN: FileCheck %s --check-prefix=DIMPL --input-file=%t/dir/d_impl.json
// DUSE:      {
// DUSE-NEXT:   "Version": "1.1",
// DUSE-NEXT:   "Data": {
// DUSE-NEXT:     "Source": "{{.*}}use.cpp",
// DUSE-NEXT:     "ProvidedModule": "",
// DUSE-NEXT:     "ImportedModules": [
// DUSE-NEXT:       "m",
// DUSE-NEXT:       "n",
// DUSE-NEXT:       "m"
// DUSE-NEXT:     ],
// DUSE-NEXT:     "ImportedHeaderUnits": []
// DUSE-NEXT:   }
// DUSE-NEXT: }
// DQ:      "ProvidedModule": "q",
// DQ-NEXT: "ImportedModules": [
// DQ-NEXT:   "m",
// DQ-NEXT:   "q:p",
// DQ-NEXT:   "n"
// DQ-NEXT: ],
// DIMPL:      "ProvidedModule": "",
// DIMPL-NEXT: "ImportedModules": [
// DIMPL-NEXT:   "m",
// DIMPL-NEXT:   "n"
// DIMPL-NEXT: ],

//--- inc.h
inline int h() { return 0; }

//--- plain.cpp
#include "inc.h"
int main() { return h(); }

//--- n.ixx
export module n;
export int fn() { return 2; }

//--- m.ixx
module;
#include "inc.h"
export module m;
import n;
export int f() { return fn() + h(); }

//--- part.ixx
export module m:part;
export int g();

//--- implpart.cpp
module m:impl;
int k() { return 3; }

//--- impl.cpp
module m;
import n;
int z() { return fn(); }

//--- use.cpp
import m;
import n;
import m;
int main() { return f(); }

//--- use1.cpp
import m;
int main() { return f(); }

//--- n2.ixx
export module n2;
export int fn2() { return 2; }

//--- use2.cpp
import n2;
int main() { return fn2(); }

//--- q.ixx
module;
#include "inc.h"
export module q;
import m;
import :p;
export import n;
export int fq() { return h(); }

//--- c.c
int x;
