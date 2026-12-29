// CL-PREDEF-SET: __FUNCTION__, __FUNCSIG__ and __FUNCDNAME__ in #pragma message
// are the names of the function around it, and empty elsewhere (cl 14.51).
// A lambda counts as its function.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /EHsc /std:c++20 /W4 /WX -- m.cpp | FileCheck --match-full-lines %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /EHsc /std:c++14 -- m.cpp | FileCheck --match-full-lines --check-prefix=CXX14 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /W4 /WX -- c.c | FileCheck --match-full-lines --check-prefix=C %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /E -- c.c | FileCheck --check-prefix=E %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs -- bad.c | FileCheck --check-prefix=BAD %s

// CHECK: m.cpp
// CHECK-NEXT: <>
// CHECK-NEXT: par <>
// CHECK-NEXT: f void __cdecl f(int) ?f@@YAXH@Z
// CHECK-NEXT: local class <f>
// CHECK-NEXT: f::L::m
// CHECK-NEXT: lambda f
// CHECK-NEXT: pragma f
// CHECK-NEXT: after <>
// CHECK-NEXT: class <>
// CHECK-NEXT: S::in
// CHECK-NEXT: init S::S
// CHECK-NEXT: N::S2::out void __cdecl N::S2::out(struct S *) const
// CHECK-NEXT: tf T __cdecl tf(T)
// CHECK-NEXT: S::tm
// CHECK-NEXT: try t
// CHECK-NEXT: catch t
// CHECK-NOT: {{.}}
// CXX14: f void __cdecl f(int) ?f@@YAXH@Z
// CXX14: f::L::m
// CXX14: S::in

//--- m.cpp
#pragma message("<" __FUNCTION__ ">")
void f(int
#pragma message("par <" __FUNCTION__ ">")
) {
#pragma message(__FUNCTION__ " " __FUNCSIG__ " " __FUNCDNAME__)
  struct L {
#pragma message("local class <" __FUNCTION__ ">")
    void m() {
#pragma message(__FUNCTION__)
    }
  };
  auto l = [] {
#pragma message("lambda " __FUNCTION__)
  };
  l();
  __pragma(message("pragma " __FUNCTION__))
}
#pragma message("after <" __FUNCTION__ ">")
struct S {
#pragma message("class <" __FUNCTION__ ">")
  void in() {
#pragma message(__FUNCTION__)
  }
  int x;
  S();
  template <class T> void tm(T);
};
S::S() : x{[] {
#pragma message("init " __FUNCTION__)
  return 1; }()} {}
namespace N {
struct S2 { void out(S *) const; };
void S2::out(S *) const {
#pragma message(__FUNCTION__ " " __FUNCSIG__)
}
}
template <class T> T tf(T t) {
#pragma message(__FUNCTION__ " " __FUNCSIG__)
  return t;
}
template <class T> void S::tm(T) {
#pragma message(__FUNCTION__)
}
int t() try {
#pragma message("try " __FUNCTION__)
  return 0;
} catch (...) {
#pragma message("catch " __FUNCTION__)
  return 1;
}

// C: c.c
// C-NEXT: g int __cdecl g(int) g
// C-NEXT: ab g cd
// C-NOT: {{.}}
// E: #pragma message("ab " __FUNCTION__ " cd")
//--- c.c
int g(int a) {
#pragma message(__FUNCTION__ " " __FUNCSIG__ " " __FUNCDNAME__)
  if (a) {
#pragma message("ab " __FUNCTION__ " cd")
  }
  return a;
}

// BAD: bad.c(2,{{[0-9]+}}): warning: expected string literal in '#pragma message'
// BAD: bad.c(3,{{[0-9]+}}): warning: expected ')' in '#pragma message'
//--- bad.c
void h(void) {
#pragma message(__func__)
#pragma message(__FUNCTION__ 1)
}
