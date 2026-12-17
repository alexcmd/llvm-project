// CL-C4065: cl 19.51 (observed): C++ only, level 3, for a switch with 'default'
// and no 'case', whatever its body, in a template when it is instantiated,
// once. Reported at the end of the body, where #pragma warning is looked up;
// so is C4060.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 /std:c++17 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /std:c++17 -Xclang -verify=c4065 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /std:c++17 /wd4065 /wd4060 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /TC -DC -Xclang -verify=none -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=none %s

// none-no-diagnostics

void g();
enum E { A, B };
void f(int a, enum E e) {
  switch (a) { default: g(); } // c4065-warning {{switch statement contains 'default' but no 'case' labels}}
  switch (a) { default:; } // c4065-warning {{contains 'default' but no 'case' labels}}
  switch (a) { { default: break; } } // c4065-warning {{contains 'default' but no 'case' labels}}
  switch (a) default: g(); // c4065-warning {{contains 'default' but no 'case' labels}}
  switch (e) { default: g(); } // c4065-warning {{contains 'default' but no 'case' labels}}
  switch (a) { case 1: default: g(); }
  switch (a) { default: g(); case 1:; }
  switch (a) { default: switch (a) { case 1:; } } // c4065-warning {{contains 'default' but no 'case' labels}}
}
void where(int a) {
  switch (a) {
  default:
    g();
  } // c4065-warning {{contains 'default' but no 'case' labels}}
#ifndef C
  switch (a) {
    ;
  } // c4065-warning {{contains no 'case' or 'default' labels}}
#endif
}
#pragma warning(push)
#pragma warning(disable : 4065)
void off(int a) {
  switch (a) { default: g(); }
  switch (a) {
  default: g();
#pragma warning(pop)
  } // c4065-warning {{contains 'default' but no 'case' labels}}
}
#ifndef C
template <class T> void t1(T a) { switch (a) { default:; } }
template <class T> void t2(T a) { switch (a) { default:; } } // c4065-warning {{contains 'default' but no 'case' labels}}
void u() { t2(1); t2('c'); } // c4065-note {{in instantiation of}}
#endif
