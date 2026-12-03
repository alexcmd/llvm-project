// cl 19.44 (observed): /WX reports C2220 "the following warning is treated as
// an error" once, before the first warning; the warnings stay warnings and
// the compilation fails. /we<n> warnings stay errors, without C2220.

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -fsyntax-only /W4 /WX -- %s 2>&1 | FileCheck --check-prefix=WX %s
// WX: cl-wx-c2220.cpp(16,{{[0-9]+}}): error: the following warning is treated as an error
// WX: cl-wx-c2220.cpp(16,{{[0-9]+}}): warning: unused variable 'x'
// WX: cl-wx-c2220.cpp(17,{{[0-9]+}}): warning: unused variable 'y'
// WX-NOT: treated as an error
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -fsyntax-only /W4 /WX /we4101 -- %s 2>&1 | FileCheck --check-prefix=WE %s
// WE-NOT: treated as an error
// WE: error: unused variable 'x'
// WE: error: unused variable 'y'
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsyntax-only /W4 /WX /wd4101 -- %s 2>&1 | FileCheck --check-prefix=WD --allow-empty %s
// WD-NOT: error
void f() { int x; }
void g() { int y; }
