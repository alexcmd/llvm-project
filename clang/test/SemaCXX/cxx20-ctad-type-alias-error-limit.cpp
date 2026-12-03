// RUN: not %clang_cc1 -fsyntax-only -std=c++20 -ferror-limit 1 %s 2>&1 | FileCheck %s
// RUN: not %clang_cc1 -fsyntax-only -std=c++20 -ferror-limit 1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fdelayed-template-parsing %s 2>&1 | FileCheck %s

// After the error limit no template is instantiated; the aggregate deduction
// guide of an alias template is then missing, and clang must not fall back to
// the record path for the alias (it crashed on a cast).

int e1 = undeclared1;
int e2 = undeclared2;
// CHECK: fatal error: too many errors emitted

template <typename T, unsigned N>
struct Array { const T member[N]; };
template <unsigned N>
using String = Array<char, N>;
String s("hello");
