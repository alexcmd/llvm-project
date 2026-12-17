// REQUIRES: x86-registered-target
// CL-PRAGMA-MESSAGE: cl 19.44 (observed): the messages of class definitions,
// templates and lambdas (eighth review, m3). The order of the instantiations at
// the end of the translation unit is that of clang.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: cat %t/cls.cpp %t/inst.cpp > %t/i.cpp

// A class: what is not in a function body, then the bodies; templates and
// members of class templates first. Under /Zc:twoPhase- (default) a class
// template is in source order and function templates print nothing.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- cls.cpp | FileCheck --match-full-lines --check-prefixes=CLS,OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 /permissive -- cls.cpp | FileCheck --match-full-lines --check-prefixes=CLS,OFF,OFF20 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /permissive- -- cls.cpp | FileCheck --match-full-lines --check-prefixes=CLS,ON %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 -- cls.cpp | FileCheck --match-full-lines --check-prefixes=CLS,ON %s
// CLS: cls.cpp
// CLS-NEXT: N1
// CLS-NEXT: I1
// CLS-NEXT: nsdmi
// CLS-NEXT: N2
// ON-NEXT: t
// CLS-NEXT: m
// CLS-NEXT: im
// CLS-NEXT: st
// CLS-NEXT: after N
// CLS-NEXT: f1
// CLS-NEXT: L1
// CLS-NEXT: L2
// CLS-NEXT: lm
// CLS-NEXT: f2
// OFF-NEXT: A1
// OFF-NEXT: Am
// OFF-NEXT: AI
// OFF-NEXT: AIm
// OFF-NEXT: A2
// OFF20-NEXT: Ax
// OFF-NEXT: after A
// ON-NEXT: A1
// ON-NEXT: AI
// ON-NEXT: A2
// ON-NEXT: Am
// ON-NEXT: An
// ON-NEXT: AIm
// ON-NEXT: Ax
// ON-NEXT: after A
// The initializer of a templated variable: outside of lambdas first.
// OFF20-NEXT: s1
// OFF20-NEXT: s2
// OFF20-NEXT: v1
// ON-NEXT: s1
// ON-NEXT: s2
// ON-NEXT: sl
// ON-NEXT: v1
// ON-NEXT: vl
// CLS-NEXT: end
// CLS-NOT: {{.}}

// The messages of __pragma and _Pragma in a class template: not printed at its
// definition under /Zc:twoPhase- (C++20: but those outside of functions).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- op.cpp | FileCheck --match-full-lines --check-prefix=OP %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 /permissive -- op.cpp | FileCheck --match-full-lines --check-prefixes=OP,OP20 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /permissive- -- op.cpp | FileCheck --match-full-lines --check-prefixes=OP,OP20,OPON %s
// OP: op.cpp
// OP20-NEXT: A
// OP20-NEXT: Ai
// OPON-NEXT: Am
// OPON-NEXT: Aj
// OP-NEXT: N
// OP-NEXT: Nm
// OP-NEXT: A
// OP-NEXT: end
// OP-NEXT: Am
// OP-NOT: {{.}}

// The body of a lambda counts twice under /Zc:twoPhase- before C++20: not a
// generic one, one in another lambda, in a class but not in a function body, at
// the beginning of a parenthesized initializer or of a statement, in the first
// part of a for that does not begin with it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- lam.cpp | FileCheck --match-full-lines --check-prefixes=LAM,LAM2 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 /permissive -- lam.cpp | FileCheck --match-full-lines --check-prefixes=LAM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 -- lam.cpp | FileCheck --match-full-lines --check-prefixes=LAM %s
// LAM: lam.cpp
// LAM-NEXT: a
// LAM-NEXT: in
// LAM2-NEXT: a
// LAM2-NEXT: in
// LAM-NEXT: cls
// LAM-NEXT: mem
// LAM2-NEXT: mem
// LAM-NEXT: paren
// LAM-NEXT: brace
// LAM2-NEXT: brace
// LAM-NEXT: arg
// LAM2-NEXT: arg
// LAM-NEXT: for1
// LAM-NEXT: for3
// LAM2-NEXT: for3
// LAM-NEXT: gen
// LAM2-NEXT: gen
// LAM-NEXT: stmt
// LAM-NEXT: comma
// LAM2-NEXT: comma
// LAM-NEXT: capture
// LAM-NEXT: body
// LAM-NEXT: do
// LAM2-NEXT: do
// LAM-NEXT: if
// LAM2-NEXT: if
// LAM-NEXT: cast
// LAM-NEXT: paren cast
// LAM-NEXT: return
// LAM2-NEXT: return
// LAM-NEXT: for expr
// LAM2-NEXT: for expr
// LAM-NEXT: for call
// LAM-NEXT: gen stmt
// LAM-NEXT: gen paren
// LAM-NEXT: if cast
// LAM-NEXT: while cast
// LAM-NEXT: for cast
// LAM-NEXT: do cast
// LAM2-NEXT: do cast
// LAM-NEXT: not cast
// LAM2-NEXT: not cast
// LAM-NOT: {{.}}

// Default arguments of member functions, initializers of static data members
// and templates with a parameter pack (ninth review, n2).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++17 -- def.cpp | FileCheck --match-full-lines --check-prefix=D17 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++17 /permissive- -- def.cpp | FileCheck --match-full-lines --check-prefix=DON %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 -- def.cpp | FileCheck --match-full-lines --check-prefix=DON %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++20 /Zc:twoPhase- -- def.cpp | FileCheck --match-full-lines --check-prefix=D20 %s
// D17: def.cpp
// D17-NEXT: spec
// D17-NEXT: spec
// D17-NEXT: a
// D17-NEXT: b
// D17-NEXT: decl
// D17-NEXT: A
// D17-NEXT: in N
// D17-NEXT: in N
// D17-NEXT: N
// D17-NEXT: n
// D17-NEXT: pda
// D17-NEXT: after
// D17-NEXT: a
// D17-NEXT: b
// D17-NEXT: decl
// D17-NEXT: ctor
// D17-NEXT: friend
// D17-NEXT: friend
// D17-NEXT: s
// D17-NEXT: s
// D17-NEXT: t
// D17-NEXT: A
// D17-DAG: f
// D17-DAG: mv
// D17-DAG: mv
// D17-DAG: pack
// D17-DAG: lam
// D17-DAG: pack
// D17-DAG: lam
// D17-DAG: pv
// D17-DAG: pv
// D17-DAG: pgen
// D17-DAG: pgen
// D17-DAG: ps
// D17-DAG: ps
// D17-DAG: pda
// D17-DAG: pda
// D17-NOT: {{.}}
// DON: def.cpp
// DON-NEXT: spec
// DON-NEXT: a
// DON-NEXT: b
// DON-NEXT: decl
// DON-NEXT: friend
// DON-NEXT: s
// DON-NEXT: t
// DON-NEXT: A
// DON-NEXT: f
// DON-NEXT: a
// DON-NEXT: b
// DON-NEXT: ctor
// DON-NEXT: ff
// DON-NEXT: friend
// DON-NEXT: in N
// DON-NEXT: N
// DON-NEXT: mv
// DON-NEXT: n
// DON-NEXT: pack
// DON-NEXT: lam
// DON-NEXT: pv
// DON-NEXT: pgen
// DON-NEXT: pda
// DON-NEXT: ps
// DON-NEXT: after
// DON-NEXT: a
// DON-NEXT: b
// DON-NEXT: decl
// DON-NEXT: ctor
// DON-NEXT: friend
// DON-NEXT: s
// DON-NEXT: t
// DON-NEXT: A
// DON-DAG: ps
// DON-DAG: ps
// DON-DAG: f
// DON-NOT: {{.}}
// D20: def.cpp
// D20-NEXT: spec
// D20-NEXT: a
// D20-NEXT: b
// D20-NEXT: decl
// D20-NEXT: friend
// D20-NEXT: t
// D20-NEXT: A
// D20-NEXT: in N
// D20-NEXT: N
// D20-NEXT: n
// D20-NEXT: pda
// D20-NEXT: after
// D20-NEXT: a
// D20-NEXT: b
// D20-NEXT: decl
// D20-NEXT: ctor
// D20-NEXT: friend
// D20-NEXT: s
// D20-NEXT: t
// D20-NEXT: A
// D20-DAG: f
// D20-DAG: mv
// D20-DAG: pack
// D20-DAG: lam
// D20-DAG: pv
// D20-DAG: pgen
// D20-DAG: ps
// D20-DAG: ps
// D20-NOT: {{.}}

// Instantiations.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- i.cpp > i1
// RUN: FileCheck --match-full-lines --check-prefix=INST1 %s < i1
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /permissive- -- i.cpp > i2
// RUN: FileCheck --match-full-lines --check-prefix=INST2 %s < i2
// INST1: end
// INST1-NEXT: A1
// INST1-NEXT: Ax
// INST1-NEXT: A2
// INST1-NEXT: last
// INST1-DAG: Am
// INST1-DAG: An
// INST1-DAG: s1
// INST1-DAG: sl
// INST1-DAG: sl
// INST1-DAG: s2
// INST1-DAG: v1
// INST1-DAG: vl
// INST1-DAG: vl
// INST1-DAG: ctor
// INST1-DAG: ctor
// INST2: end
// INST2: last
// INST2-NOT: {{^}}{{An|s1|s2|v1|vl}}
// INST2-DAG: Am
// INST2-DAG: sl
// INST2-NOT: {{^}}{{An|s1|s2|v1|vl}}

// Before C++20 a #pragma message between the '=' of a templated variable and the
// first token of its initializer prints at the definition only, any other at the
// instantiations only (cl 19.51, F50).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /std:c++17 -- vt.cpp | FileCheck --match-full-lines --check-prefix=VT %s
// VT: vt.cpp
// VT-NEXT: v lead
// VT-NEXT: l lead
// VT-NEXT: s lead
// VT-NEXT: m lead
// VT-NEXT: end
// VT-DAG: v arg
// VT-DAG: v arg
// VT-DAG: l body
// VT-DAG: l body
// VT-DAG: s mid
// VT-DAG: m arg
// VT-NOT: {{.}}

//--- vt.cpp
template <class T> T v =
#pragma message("v lead")
    T(
#pragma message("v arg")
        1);
template <class T> T unused{
#pragma message("unused")
    1};
template <class T> int l =
#pragma message("l lead")
    [] {
#pragma message("l body")
      return 1; }();
template <class T> struct S {
  static T s;
};
template <class T> T S<T>::s =
#pragma message("s lead")
    T(1) +
#pragma message("s mid")
    T(2);
struct M {
  template <class T> static constexpr T m =
#pragma message("m lead")
      T(
#pragma message("m arg")
          1);
};
#pragma message("end")
int i = v<int> + v<char> + l<int> + S<int>::s + M::m<int>;
//--- cls.cpp
struct N {
#pragma message("N1")
  void m() {
#pragma message("m")
  }
  template <class U> void t() {
#pragma message("t")
  }
  struct I {
#pragma message("I1")
    void im() {
#pragma message("im")
    }
  };
  int x = [] {
#pragma message("nsdmi")
    return 1; }();
  static void st() {
#pragma message("st")
  }
#pragma message("N2")
};
#pragma message("after N")
void f() {
#pragma message("f1")
  struct L {
#pragma message("L1")
    void lm() {
#pragma message("lm")
    }
#pragma message("L2")
  };
#pragma message("f2")
}
template <class T> struct A {
#pragma message("A1")
  void m() {
#pragma message("Am")
  }
  template <class U> void n() {
#pragma message("An")
  }
  struct AI {
#pragma message("AI")
    void im() {
#pragma message("AIm")
    }
  };
  int x = [] {
#pragma message("Ax")
    return 1; }();
  static int s;
#pragma message("A2")
};
#pragma message("after A")
template <class T> int A<T>::s = 1 +
#pragma message("s1")
    [] {
#pragma message("sl")
      return 1; }()
#pragma message("s2")
    ;
template <class T> int v = 1 +
#pragma message("v1")
    [] {
#pragma message("vl")
      return 1; }();
#pragma message("end")
//--- inst.cpp
template <class T> struct Ct {
  int i;
  Ct();
};
template <class T> Ct<T>::Ct() : i([] {
#pragma message("ctor")
                                   return 1; }()) {}
void u() {
  A<int> a;
  a.m();
  a.n<int>();
  Ct<int> c;
}
int sv = A<int>::s + v<int>;
#pragma message("last")
//--- op.cpp
template <class T> struct A {
  __pragma(message("A")) int i;
  void m() { _Pragma("message(\"Am\")") }
  struct I {
    __pragma(message("Ai")) int i;
    void j() { __pragma(message("Aj")) }
  };
};
struct N {
  __pragma(message("N")) int i;
  void m() { __pragma(message("Nm")) }
};
void u() {
  A<int> a;
  a.m();
}
#pragma message("end")
//--- lam.cpp
auto a = [] {
#pragma message("a")
  auto in = [] {
#pragma message("in")
  };
};
struct C {
  int c = [] {
#pragma message("cls")
    return 1; }();
  int m() {
    return [] {
#pragma message("mem")
      return 1; }();
  }
};
int paren([] {
#pragma message("paren")
  return 1; }());
int brace{[] {
#pragma message("brace")
  return 1; }()};
int g(int);
int arg(g([] {
#pragma message("arg")
  return 1; }()));
void f() {
  for (int i = [] {
#pragma message("for1")
         return 1; }(); i; i = [] {
#pragma message("for3")
         return 0; }())
    ;
  // At the definition and, before C++20, at the instantiation.
  auto gen = [](auto) {
#pragma message("gen")
  };
  gen(1);
  [] {
#pragma message("stmt")
  }(), [] {
#pragma message("comma")
  }();
  [x = [] {
#pragma message("capture")
     return 1; }()] {
#pragma message("body")
  };
  do
    [] {
#pragma message("do")
    }();
  while (0);
  if ([] {
#pragma message("if")
        return 1; }())
    ;
  int(g([] {
#pragma message("cast")
    return 1; }()));
  int p(int([] {
#pragma message("paren cast")
    return 1; }()));
}
int r() {
  return [] {
#pragma message("return")
    return 1; }();
}
void h() {
  for ([] {
#pragma message("for expr")
       }();
       ;)
    break;
  for (g([] {
#pragma message("for call")
         return 1; }());
       ;)
    break;
  [](auto) {
#pragma message("gen stmt")
  }(1);
  int q([](auto) {
#pragma message("gen paren")
    return 1; }(1));
  if (int([] {
#pragma message("if cast")
        return 1; }()))
    while (int([] {
#pragma message("while cast")
             return 1; }()))
      for (; int([] {
#pragma message("for cast")
             return 1; }());)
        break;
  do
    ;
  while (int([] {
#pragma message("do cast")
    return 0; }()));
  if (!int([] {
#pragma message("not cast")
        return 1; }()))
    ;
}
//--- def.cpp
#define L(s) [] { __pragma(message(s)) return 1; }()
template <class... T> int sp(T...) { return 1; }
template <> int sp<int>(int) {
  return [](auto) { __pragma(message("spec")) return 1; }(1);
}
template <class T> struct A {
  int f(int x = L("a"), int y = L("b")) { __pragma(message("f")) return x; }
  int decl(int x = L("decl"));
  A(int x = L("ctor")) {}
  friend int ff(A, int x = L("friend")) { __pragma(message("ff")) return x; }
  static inline int s = L("s");
  enum { __pragma(message("t")) t };
#pragma message("A")
};
struct N {
  static inline int s = L("in N");
#pragma message("N")
  template <class T> static inline int mv = L("mv");
  template <class T> static inline int n =
#pragma message("n")
      1;
};
template <class... T> int pack(T...) {
  __pragma(message("pack"))
  return L("lam");
}
template <class... T> int pv = L("pv");
template <class... T> int pgen(T...) {
  return [](auto) { __pragma(message("pgen")) return 1; }(1);
}
template <class... T>
int pda(int x = [](auto) { __pragma(message("pda")) return 1; }(1)) {
  return x;
}
template <class... T> struct PS {
  static inline int s = L("ps");
};
#pragma message("after")
int u(A<int> &a) {
  return a.f() + N::mv<int> + N::n<int> + pack(1) + pack(1, 2) + pv<int> +
         pv<> + pgen(1) + pgen() + PS<int>::s + PS<>::s +
         pda<int>() + pda<>();
}
