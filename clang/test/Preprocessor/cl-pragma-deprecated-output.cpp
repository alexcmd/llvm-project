// CL-PRAGMA-DEPRECATED: /E, /EP and /P print #pragma deprecated and
// __pragma(deprecated()), with the list after macro expansion, as cl does, so
// the preprocessed file gives the same C4995.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /E -- %s | FileCheck --check-prefix=OUT %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /EP -- %s | FileCheck --check-prefix=OUT %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /EP -- %s > %t.cpp
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /Zs /W3 -- %t.cpp 2>&1 | FileCheck --check-prefix=WARN %s

void f1(); void f2(); void f3(); void f4();
#pragma deprecated(f1, f2)
#define M f3
#pragma   deprecated ( M )
#define DEP(x) __pragma(deprecated(x))
DEP(f4)
void g() { f1(); f2(); f3(); f4(); }

// OUT: void f1(); void f2(); void f3(); void f4();
// OUT-NEXT: {{^}}#pragma deprecated(f1, f2)
// OUT: {{^}}#pragma deprecated(f3)
// OUT: {{^}}#pragma deprecated(f4)
// OUT: void g()
// WARN: warning: 'f1': name was marked as #pragma deprecated
// WARN: warning: 'f2': name was marked as #pragma deprecated
// WARN: warning: 'f3': name was marked as #pragma deprecated
// WARN: warning: 'f4': name was marked as #pragma deprecated
