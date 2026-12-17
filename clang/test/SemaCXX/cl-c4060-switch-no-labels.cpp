// CL-C4060: cl 19.51 (observed): C++ only, level 3, for every switch without a
// label, whatever its body; in a template when it is instantiated, once. cl has
// no warning for an empty switch body nor for a constant condition that no case
// matches.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 /std:c++17 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /std:c++17 -Xclang -verify=c4060 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /std:c++17 /wd4060 /wd4702 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /TC -DC -Xclang -verify=none -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s

// none-no-diagnostics

int g();
void f(int a) {
  switch (a); // c4060-warning {{switch statement contains no 'case' or 'default' labels}} std-warning {{switch statement has empty body}} std-note {{put the semicolon on a separate line}}
  switch (a) {} // c4060-warning {{contains no 'case' or 'default' labels}}
  switch (a) { g(); } // c4060-warning {{contains no 'case' or 'default' labels}}
  switch (a) g(); // c4060-warning {{contains no 'case' or 'default' labels}}
  switch (a) case 1:;
  switch (7) { case 1: g(); } // std-warning {{no case matching constant switch condition '7'}}
  switch (a) { case 1: switch (a); } // c4060-warning {{contains no 'case' or 'default' labels}} std-warning {{switch statement has empty body}} std-note {{put the semicolon on a separate line}}
}
#ifndef C
void i() { switch (int x = g(); x) {} } // c4060-warning {{contains no 'case' or 'default' labels}}
template <class T> void t1(T a) { switch (a) {} }
template <class T> void t2(T a) { switch (a) {} } // c4060-warning {{contains no 'case' or 'default' labels}}
void u() { t2(1); t2('c'); } // c4060-note {{in instantiation of}}
#endif
