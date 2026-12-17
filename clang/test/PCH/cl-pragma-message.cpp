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

// A template with a parameter pack that printed in the PCH does not print in its
// users (C++20 /Zc:twoPhase-; tenth review, p1).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c++20 /Zc:twoPhase- /Ycpack.h /Fppack.pch /Fop.obj -- pack.cpp | FileCheck --check-prefix=YCPACK %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c++20 /Zc:twoPhase- /Yupack.h /Fppack.pch /Fou.obj -- upack.cpp | FileCheck --match-full-lines --check-prefix=YUPACK %s
// YCPACK-DAG: in pk
// YCPACK-DAG: in pv
// YUPACK: upack.cpp
// YUPACK-NEXT: in pw
// YUPACK-NOT: {{.}}

// A variable template of a PCH: what is in front of its initializer printed
// there (F50).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c++17 /Ycvar.h /Fpvar.pch /Fop.obj -- var.cpp | FileCheck --match-full-lines --check-prefix=YCVAR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c++17 /Yuvar.h /Fpvar.pch /Fou.obj -- uvar.cpp | FileCheck --match-full-lines --check-prefix=YUVAR %s
// YCVAR: v lead
// YCVAR-NOT: v arg
// YUVAR: uvar.cpp
// YUVAR-NEXT: v arg
// YUVAR-NEXT: v arg
// YUVAR-NOT: {{.}}

//--- var.h
#pragma once
template <class T> T v =
#pragma message("v lead")
    T(
#pragma message("v arg")
        1);
//--- var.cpp
#include "var.h"
//--- uvar.cpp
#include "var.h"
int i = v<int> + v<char>;
//--- pack.h
#pragma once
template <class... T> int pk(T...) {
#pragma message("in pk")
  return 1;
}
template <class... T> int pw(T...) {
#pragma message("in pw")
  return 1;
}
template <class... T> int pv = [] {
#pragma message("in pv")
  return 1; }();
inline int a() { return pk(1) + pv<int>; }
//--- pack.cpp
#include "pack.h"
//--- upack.cpp
#include "pack.h"
int c = pk(1, 2) + pw(1) + pw() + pv<>;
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
