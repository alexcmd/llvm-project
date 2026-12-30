// CL-LINE-DIRECTIVES: the line directives of cl /E and /P (cl 19.51, observed):
// '#line 1 "file"' without flags, nothing of the built-in macros and the
// command line, an external header between "#pragma external_header(push)" and
// "(pop)", which the second compile reads back.

// RUN: rm -rf %t && split-file %s %t && cd %t

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /DX=1 -- t.cpp \
// RUN:   | FileCheck %s --check-prefix=E --match-full-lines
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /P /DX=1 /Fip.i -- t.cpp
// RUN: FileCheck %s --check-prefix=E --match-full-lines --input-file=p.i
// E-NOT:  {{.*}}<built-in>{{.*}}
// E-NOT:  {{# [0-9].*}}
// E:      #line 1 "t.cpp"
// E-NEXT: int a;
// E-NEXT: #line 1 "{{.*}}h.h"
// E-NEXT: int h;
// E-NEXT: #line 3 "t.cpp"
// E-NEXT: int b = 1;
// E-NEXT: #line 100 "foo.x"
// E-NEXT: int c;
// E-NOT:  {{# [0-9].*}}

// Between two /FI files cl is at line 1 of the main file.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /FIh.h /FIf.h -- m.cpp \
// RUN:   | FileCheck %s --check-prefix=FI --match-full-lines
// FI:      #line 1 "m.cpp"
// FI-NEXT: #line 1 "{{.*}}h.h"
// FI-NEXT: int h;
// FI-NEXT: #line 1 "m.cpp"
// FI-NEXT: #line 1 "{{.*}}f.h"
// FI-NEXT: int f;
// FI-NEXT: #line 1 "m.cpp"
// FI-NEXT: int m;

// An external header.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W4 /external:W0 \
// RUN:   /external:I sys /E -- s.cpp > s.i
// RUN: FileCheck %s --check-prefix=SYS --match-full-lines --input-file=s.i
// SYS:      #line 1 "s.cpp"
// SYS-NEXT: #pragma external_header(push)
// SYS-NEXT: #line 1 "sys{{.*}}s.h"
// SYS-NEXT: int s(int v) { int unused; return v; }
// SYS-NEXT: #line 1 "{{.*}}n.h"
// SYS-NEXT: int n(int v) { int unused; return v; }
// SYS-NEXT: #line 3 "sys{{.*}}s.h"
// SYS-NEXT: int s2(int v) { int unused; return v; }
// SYS-NEXT: #pragma external_header(pop)
// SYS-NEXT: #line 2 "s.cpp"
// SYS-NEXT: int user(int v) { int unused; return v; }

// Compiled again, the header stays quiet and the source does not.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W4 /external:W0 \
// RUN:   /c /TP /Fos.obj -- s.i 2>&1 | FileCheck %s --check-prefix=AGAIN
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W4 /c /TP /Fos.obj \
// RUN:   -- s.i 2>&1 | FileCheck %s --check-prefix=AGAIN
// AGAIN-NOT: s.h(
// AGAIN-NOT: n.h(
// AGAIN:     s.cpp(2,{{[0-9]+}}): warning: unused variable 'unused'
// AGAIN-NOT: s.h(
// AGAIN-NOT: n.h(

// ... and preprocessed again it keeps the marks.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /TP -- s.i \
// RUN:   | FileCheck %s --check-prefix=TWICE --match-full-lines
// TWICE:     #pragma external_header(push)
// TWICE:     #line 1 "sys{{.*}}s.h"
// TWICE:     #pragma external_header(pop)
// TWICE:     #line 2 "s.cpp"

// The source of a preprocessed file is the one its first line names.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E /TC -- c.c > c.i
// cl takes a .i file as C++ only with /TP (D9024 without it), as with any file of an unknown extension.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /clang:-S \
// RUN:   /clang:-emit-llvm /Foc.ll /TP -- c.i
// RUN: FileCheck %s --check-prefix=NAME --input-file=c.ll
// NAME: source_filename = "c.c"

// The pragma in a source: up to the pop of the same file; a pop too many does
// nothing.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W4 /Zs -- p.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PRAGMA
// PRAGMA-NOT: warning
// PRAGMA:     p.cpp(1,{{[0-9]+}}): warning: unused variable 'u1'
// PRAGMA-NOT: warning: unused
// PRAGMA:     foo.h(9,{{[0-9]+}}): warning: #pragma external_header expected '(push)' or '(pop)'
// PRAGMA:     foo.h(7,{{[0-9]+}}): warning: unused variable 'u4'
// PRAGMA-NOT: warning:

// The GNU form on request, and in the files of -save-temps.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E \
// RUN:   /clang:-fno-use-line-directives -- t.cpp | FileCheck %s --check-prefix=GNU
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /clang:-save-temps /DX=1 \
// RUN:   /Fot.obj -- t.cpp
// RUN: FileCheck %s --check-prefix=GNU --input-file=t.ii
// GNU: # 1 "t.cpp"
// GNU: # 1 "{{.*}}h.h" 1

//--- t.cpp
int a;
#include "h.h"
int b = X;
#line 100 "foo.x"
int c;
//--- h.h
int h;
//--- f.h
int f;
//--- m.cpp
int m;
//--- s.cpp
#include <s.h>
int user(int v) { int unused; return v; }
//--- sys/s.h
int s(int v) { int unused; return v; }
#include "n.h"
int s2(int v) { int unused; return v; }
//--- sys/n.h
int n(int v) { int unused; return v; }
//--- c.c
int c;
//--- p.cpp
int p1(int v) { int u1; return v; }
#pragma external_header(push)
int p2(int v) { int u2; return v; }
#line 5 "foo.h"
int p3(int v) { int u3; return v; }
#pragma external_header(pop)
int p4(int v) { int u4; return v; }
#pragma external_header(pop)
#pragma external_header(foo)
