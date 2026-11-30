// REQUIRES: x86-registered-target
// CL-PRAGMA-MESSAGE: the #pragma message texts of the templates of a PCH print
// at the instantiations in its users, as in cl (eighth review, m2).

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Ycp.h /Fpp.pch /Fop.obj -- p.cpp | FileCheck --match-full-lines --check-prefix=YC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Yup.h /Fpp.pch /Fou.obj -- u.cpp | FileCheck --match-full-lines --check-prefix=YU %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /permissive- /Ycp.h /Fpp.pch /Fop.obj -- p.cpp | FileCheck --match-full-lines --check-prefix=YCP %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /permissive- /Yup.h /Fpp.pch /Fou.obj -- u.cpp | FileCheck --match-full-lines --check-prefix=YUP %s

// YC: in S
// YC-NEXT: in g
// YC-NEXT: top
// YC-NOT: in f
// YU: u.cpp
// YU-NEXT: in S
// YU-DAG: in f
// YU-DAG: in l
// YU-DAG: in l
// YU-DAG: in f
// YU-DAG: in l
// YU-DAG: in l
// YU-DAG: in g
// YU-NOT: top
// YCP: in f
// YCP-NEXT: in l
// YCP-NEXT: in S
// YCP-NEXT: in g
// YCP-NEXT: top
// YUP: u.cpp
// YUP-NEXT: in S
// YUP-NEXT: in g
// YUP-NOT: {{.}}

//--- p.h
#pragma once
template <class T> int f(T t) {
#pragma message("in f")
  auto l = [] {
#pragma message("in l")
  };
  return 1;
}
template <class T> struct S {
#pragma message("in S")
  T t;
  int g() {
#pragma message("in g")
    return 0;
  }
};
#pragma message("top")
//--- p.cpp
#include "p.h"
//--- u.cpp
#include "p.h"
int x = f(1) + f(2L);
S<int> s;
int y = s.g();
