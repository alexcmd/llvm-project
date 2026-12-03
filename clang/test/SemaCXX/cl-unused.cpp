// CL-UNUSED: cl 19.44 (observed) has no warning for unused variables at
// namespace scope, and reports C4100 for a template only when it is
// instantiated (once per parameter).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -Wunused-variable -Wunused-const-variable -Wunused-parameter -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -Wunused-variable -Wunused-const-variable -Wunused-parameter -fsyntax-only -verify=std %s

static int x; // std-warning {{unused variable 'x'}}
static const int z = 1; // std-warning {{unused variable 'z'}}
namespace { int y; } // std-warning {{unused variable 'y'}}
auto l = [] {}; // std-warning {{unused variable 'l'}}
void loc() { int a; } // cl-warning {{unused variable 'a'}} std-warning {{unused variable 'a'}}

template <class T> void f1(int p) {} // std-warning {{unused parameter 'p'}}
template <class T> void f2(int q) {} // cl-warning {{unused parameter 'q'}} std-warning {{unused parameter 'q'}}
template void f2<int>(int); // cl-note {{in instantiation of function template specialization 'f2<int>' requested here}}
template void f2<char>(int);
template <class T> struct Q { void f(int); };
template <class T> void Q<T>::f(int r) {} // std-warning {{unused parameter 'r'}}
void plain(int s) {} // cl-warning {{unused parameter 's'}} std-warning {{unused parameter 's'}}
