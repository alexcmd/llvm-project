// CL-SHADOW: cl 19.44 (observed) reports C4456 (local), C4457 (parameter),
// C4458 (class member, also of a base class) and C4459 (global) at /W4 only;
// silent on a constructor parameter hiding a member (modified or not), an
// enumerator hiding a variable, and a lambda's variable hiding a member of
// the enclosing class.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -Wshadow -Wno-shadow-field-in-constructor-modified -verify=cl -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -Wshadow -verify=std -verify-ignore-unexpected=note %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W3 /std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=W3 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 /std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// W3-NOT: warning
// W4: warning: declaration shadows a field of 'S' [-Wshadow]
// W4-NOT: -Wshadow-field-in-constructor-modified

int g;
struct S {
  int m;
  static int sm;
  void f() { int m = 1; (void)m; } // cl-warning {{declaration shadows a field of 'S'}} std-warning {{declaration shadows a field of 'S'}}
  void f2(int m) { (void)m; } // cl-warning {{declaration shadows a field of 'S'}} std-warning {{declaration shadows a field of 'S'}}
  void f3() { int sm = 0; (void)sm; } // cl-warning {{declaration shadows a static data member of 'S'}} std-warning {{declaration shadows a static data member of 'S'}}
  void f4() { auto l = [](int m) { return m; }; (void)l; }
};
void h() { int x = 1; { int x = 2; (void)x; } (void)x; } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
void h2() { int g = 3; (void)g; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
void h3(int p) { { int p = 1; (void)p; } } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
void h5() { int y = 0; auto l = [&]() { int y = 1; return y; }; (void)l; (void)y; }
void h6(int g) { (void)g; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
typedef int T;
void h7() { int T = 0; (void)T; }

struct A {
  int m;
  A(int m) : m(m) {}
  A(int m, int) { this->m = m; m = 2; } // std-warning {{modifying constructor parameter 'm' that shadows a field of 'A'}}
  static void s() { int m = 0; (void)m; }
};
struct B { int bm; static int bs; };
struct D : B {
  void f() { int bm = 0; (void)bm; } // cl-warning {{declaration shadows a field of 'B'}}
  void g(int bs) { (void)bs; } // cl-warning {{declaration shadows a static data member of 'B'}}
  static void s() { int bm = 0; (void)bm; }
};
namespace N { int nv; void k() { int nv = 0; (void)nv; } } // cl-warning {{declaration shadows a variable in namespace 'N'}} std-warning {{declaration shadows a variable in namespace 'N'}}
void t1() { typedef long T; T x = 0; (void)x; } // cl-warning {{declaration shadows a typedef in the global namespace}} std-warning {{declaration shadows a typedef in the global namespace}}
int gv;
void t2() { enum { gv }; } // std-warning {{declaration shadows a variable in the global namespace}}
struct M { int m; void f() { auto l = [this]() { int m = 1; return m; }; (void)l; } }; // std-warning {{declaration shadows a field of 'M'}}
void t5() { int z = 0; auto l = [z]() { int z = 1; return z; }; (void)l; } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
