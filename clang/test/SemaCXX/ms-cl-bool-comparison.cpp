// CL-C4804: cl.exe (14.51, observed) compiles a < b < c; in C++ a bool ordered
// with a value of another type is C4804, level 1, in C it is silent.

// RUN: %clang_cl -std:c++17 /W4 -fsyntax-only -Xclang -verify -- %s
// RUN: %clang_cl -std:c++17 -fsyntax-only -Xclang -verify -- %s
// RUN: %clang_cl /W0 -std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=QUIET %s
// RUN: %clang_cl /wd4804 -std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=QUIET %s
// RUN: %clang_cl /TC /W4 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=QUIET %s
// QUIET-NOT: {{warning|error}}:

#ifdef __cplusplus
bool f(int a, int b, int c, bool q) {
  bool r = a < b < c; // expected-warning {{'<': unsafe use of type 'bool' in operation}}
  r |= (a < b) > c;   // expected-warning {{'>': unsafe use of type 'bool' in operation}}
  r |= a < b <= 1.5;  // expected-warning {{'<=': unsafe use of type 'bool' in operation}}
  r |= q < c;         // expected-warning {{'<': unsafe use of type 'bool' in operation}}
  r |= a < b < q;
  r |= a == b == c;
  return r;
}

template <class T> bool t(T a, T b, T c) {
  return a < b < c; // expected-warning {{'<': unsafe use of type 'bool' in operation}}
}
bool ut() { return t(1, 2, 3); } // expected-note {{in instantiation of}}

template <class... A> bool fold(A... a) {
  return (a < ...); // expected-warning {{'<': unsafe use of type 'bool' in operation}}
}
bool ufold() { return fold(1, 2, 3); } // expected-note {{in instantiation of}}

template <class... A> bool fold_eq(A... a) { return (a == ...); }
bool ufold_eq() { return fold_eq(1, 2, 3); }
#else
int g(int a, int b, int c) { return a < b < c; }
#endif
