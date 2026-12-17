// CL-DX-ECHO: cl 19.44 prints the file name (no directory) of each source it
// compiles, also with /nologo: on stdout, on stderr for /E, /EP and /P, and
// "Generating Code..." on stdout once more than one source was compiled (not
// with /MP). Nothing with -###. cl 19.51 compiles in batches of up to 20
// consecutive sources of one language, with "Compiling..." between them; /GL
// generates no code, and if no object is made there is neither line.

// RUN: rm -rf %t && mkdir -p %t/sub
// RUN: cp %s %t/sub/one.c
// RUN: cp %s %t/two.c
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -- sub/one.c 2>/dev/null | FileCheck --check-prefix=ONE --match-full-lines %s
// ONE: one.c
// ONE-NOT: Generating

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -- sub/one.c two.c 2>/dev/null | FileCheck --check-prefix=TWO --match-full-lines %s
// TWO: one.c
// TWO-NEXT: two.c
// TWO-NEXT: Generating Code...

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /MP2 -- sub/one.c two.c 2>/dev/null | FileCheck --check-prefix=MP --match-full-lines %s
// MP: one.c
// MP-NEXT: two.c
// MP-NOT: Generating

// RUN: cp %s %t/three.cpp
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -- two.c sub/one.c three.cpp 2>/dev/null | FileCheck --check-prefixes=BATCH,BATCHGEN --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /FA -- two.c sub/one.c three.cpp 2>/dev/null | FileCheck --check-prefixes=BATCH,BATCHGEN --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /GL -- two.c sub/one.c three.cpp 2>/dev/null | FileCheck --check-prefix=BATCH --implicit-check-not=Generating --match-full-lines %s
// BATCH: two.c
// BATCH-NEXT: one.c
// BATCHGEN-NEXT: Generating Code...
// BATCH-NEXT: Compiling...
// BATCH-NEXT: three.cpp
// BATCHGEN-NEXT: Generating Code...
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- two.c sub/one.c three.cpp 2>/dev/null | FileCheck --check-prefix=NOOBJ --match-full-lines %s
// NOOBJ: two.c
// NOOBJ-NEXT: one.c
// NOOBJ-NEXT: three.cpp
// NOOBJ-NOT: {{.}}
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -- two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c two.c sub/one.c 2>/dev/null | FileCheck --check-prefix=MANY --match-full-lines %s
// MANY-COUNT-20: two.c
// MANY-NEXT: Generating Code...
// MANY-NEXT: Compiling...
// MANY-NEXT: one.c
// MANY-NEXT: Generating Code...

// A header unit is echoed by the name of the header, with an object or not.
// RUN: cp %s %t/p.h
// RUN: cp %s %t/a.h
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /exportHeader p.h a.h 2>/dev/null | FileCheck --check-prefix=HU --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /exportHeader p.h a.h /Fo 2>/dev/null | FileCheck --check-prefixes=HU,HUOBJ --match-full-lines %s
// HU: p.h
// HU-NEXT: a.h
// HUOBJ-NEXT: Generating Code...
// HU-NOT: {{.}}

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /E -- two.c 2>&1 >/dev/null | FileCheck --check-prefix=PP --match-full-lines %s
// PP: two.c

// Also on stderr if stdout carries an output of the compile (ninth review, o3).
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-S /clang:-emit-llvm /clang:-o- -- two.c 2>&1 >o.ll | FileCheck --check-prefix=PP --match-full-lines %s
// RUN: cd %t && FileCheck --check-prefix=IR %s < o.ll
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /clang:-MD /clang:-MF- -- two.c 2>&1 >o.d | FileCheck --check-prefix=PP --match-full-lines %s
// RUN: cd %t && FileCheck --check-prefix=DEP %s < o.d
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -ast-dump -- two.c 2>&1 >o.ast | FileCheck --check-prefix=PP --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-record-layouts -- two.c 2>&1 >o.ast | FileCheck --check-prefix=PP --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -stats-file=- -- two.c 2>&1 >o.ast | FileCheck --check-prefix=PP --match-full-lines %s
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /sourceDependencies- -- two.c 2>/dev/null | FileCheck --check-prefix=JSON --match-full-lines %s
// IR-NOT: two.c
// IR: ModuleID
// DEP-NOT: {{^}}two.c
// DEP: two.{{o|obj}}: two.c
// JSON: two.c
// JSON-NEXT: {

// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- two.c | count 0

int f(void) { return 0; }
