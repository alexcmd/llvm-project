// REQUIRES: x86-registered-target
// CL-PRAGMA-MESSAGE: the text of #pragma message is on the standard output of a
// compile, as in cl, but never in output that another program reads: no message
// when only preprocessing (cl /E has none), the standard error stream when the
// output of the compile is the standard output (eighth review, S1).

// RUN: rm -rf %t && split-file %s %t && cd %t

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /clang:-frewrite-includes -- m.cpp > rw.cpp 2> rw.err
// RUN: FileCheck --check-prefix=NONE --input-file=rw.err --allow-empty %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Forw.obj -- rw.cpp | FileCheck --match-full-lines --check-prefix=COMPILE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-MM -- m.cpp 2>&1 | FileCheck --check-prefix=DEPS --implicit-check-not=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /clang:-MM -- m.cpp 2>&1 | FileCheck --check-prefix=DEPS --implicit-check-not=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-M -- m.cpp 2>&1 | FileCheck --check-prefix=DEPS --implicit-check-not=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-E /clang:-dM -- m.cpp 2>&1 | FileCheck --check-prefix=MACROS --implicit-check-not=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -Eonly -- m.cpp 2>&1 | FileCheck --allow-empty --check-prefix=NONE %s
// NONE-NOT: MSG
// DEPS: m.o: m.cpp
// MACROS: #define X 1

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-S /clang:-emit-llvm /clang:-o- -- m.cpp > o.ll 2> o.err
// RUN: FileCheck --check-prefix=IR --implicit-check-not=MSG --input-file=o.ll %s
// RUN: FileCheck --check-prefix=MSG --input-file=o.err %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-S /clang:-o- -- m.cpp > o.s 2> o.err
// RUN: FileCheck --check-prefix=NONE --input-file=o.s %s
// RUN: FileCheck --check-prefix=MSG --input-file=o.err %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -ast-dump -- m.cpp > o.ast 2> o.err
// RUN: FileCheck --check-prefix=AST --implicit-check-not=MSG --input-file=o.ast %s
// RUN: FileCheck --check-prefix=MSG --input-file=o.err %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -ast-print -- m.cpp > o.ast 2> o.err
// RUN: FileCheck --check-prefix=NONE --input-file=o.ast %s
// RUN: FileCheck --check-prefix=MSG --input-file=o.err %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /clang:-MD /clang:-MF- -- m.cpp > o.d 2> o.err
// RUN: FileCheck --check-prefix=DEPFILE --implicit-check-not=MSG --input-file=o.d %s
// RUN: FileCheck --check-prefix=MSG --input-file=o.err %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-vtable-layouts -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// Other dumps (ninth review, n1).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-record-layouts -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-record-layouts-simple -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-record-layouts-canonical -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -fdump-record-layouts-complete -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -dump-deserialized-decls -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -dump-coverage-mapping -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -serialize-diagnostic-file -Xclang - -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -Xclang -diagnostic-log-file -Xclang - -- m.cpp 2>&1 >o.v | FileCheck --check-prefix=MSG %s
// IR: define {{.*}}@main
// AST: TranslationUnitDecl
// DEPFILE: : m.cpp
// MSG: {{^}}MSG

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Fom.obj -- m.cpp | FileCheck --match-full-lines --check-prefix=COMPILE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /FA /Fom.obj -- m.cpp | FileCheck --match-full-lines --check-prefix=COMPILE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /showIncludes /Fom.obj -- m.cpp | FileCheck --match-full-lines --check-prefix=COMPILE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- m.cpp | FileCheck --match-full-lines --check-prefix=COMPILE %s
// COMPILE: MSG

// The text is UTF-8; as in cl a byte that is not, \xE9, is left out.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /utf-8 -- x.cpp | FileCheck --match-full-lines --check-prefix=BYTES %s
// BYTES: a:é b: c:é d: end

//--- h.h
#define X 1
#pragma message("MSG")
//--- m.cpp
#include "h.h"
int main() { return X; }
//--- x.cpp
#pragma message("a:é b:\xE9 c:\xC3\xA9 d:\x80 end")
