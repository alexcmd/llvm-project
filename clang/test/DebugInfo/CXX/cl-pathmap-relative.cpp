// REQUIRES: x86-registered-target, system-windows
// /pathmap with a relative replacement: the CodeView names of a header next to
// the main file and of the main file, as in cl 19.44 (observed; eighth review,
// S3).

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /experimental:deterministic /pathmap:%t=. /Fom.obj -- src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=DOT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /experimental:deterministic /pathmap:%t=.\. /Fom.obj -- %t\src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=DOTS %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /experimental:deterministic /pathmap:%t=q /Fom.obj -- src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=Q %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /experimental:deterministic /pathmap:%t=q/r /Fom.obj -- %t\src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=SLASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /experimental:deterministic /pathmap:%t= /Fom.obj -- src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=EMPTY %s
// The directory itself is empty, as cl (ninth review, n3).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Z7 /experimental:deterministic /pathmap:%t= /clang:-S /clang:-emit-llvm /clang:-o- -- src\m.cpp | FileCheck --check-prefix=EMPTYDIR %s
// RUN: %clang -target x86_64-w64-mingw32 -gcodeview -gdwarf -ffile-prefix-map=%t= -S -emit-llvm -o - src\m.cpp -fms-extensions | FileCheck --check-prefix=EMPTYDIR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Z7 /clang:-ffile-prefix-map=%t=q /Fom.obj -- %t\src\m.cpp
// RUN: llvm-readobj --codeview m.obj | FileCheck --check-prefix=Q %s

// DOT-DAG: Filename: .\src\h.h (
// DOT-DAG: Filename: .\src\m.cpp (
// DOTS-DAG: Filename: .\.\src\h.h (
// DOTS-DAG: Filename: .\.\src\m.cpp (
// Q-DAG: Filename: q\src\h.h (
// Q-DAG: Filename: q\src\m.cpp (
// SLASH-DAG: Filename: q/r\src\h.h (
// SLASH-DAG: Filename: q/r\src\m.cpp (
// EMPTY-DAG: Filename: \src\h.h (
// EMPTY-DAG: Filename: \src\m.cpp (

// EMPTYDIR: !DICompileUnit({{.*}}file: ![[CU:[0-9]+]],
// EMPTYDIR: ![[CU]] = !DIFile(filename: "src\\m.cpp", directory: "",
// EMPTYDIR: !DIFile(filename: "src\\m.cpp", directory: "\\",

//--- src/m.cpp
#include "h.h"
int main() { return h(); }
//--- src/h.h
__declspec(noinline) inline int h() { return 1; }
