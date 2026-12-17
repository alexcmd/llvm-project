// CL-ALIGNAS-SUBJECT: cl 19.51 (observed): C2024 where alignas does not apply;
// a 'register' variable, an enumeration and a function template are accepted.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++14 -fsyntax-only -fcxx-exceptions -fexceptions -Wno-deprecated-register -Wno-microsoft-padded-alignas -verify %s

typedef alignas(16) int T1; // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
typedef int T2 alignas(16); // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
alignas(16) void f1(); // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
void f2(alignas(16) int p); // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
struct S {
  alignas(16) void m(); // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
  alignas(16) int b : 3; // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
  alignas(16) int d;
  template <class T> alignas(16) void mt(T);
};
void f3() {
  register alignas(16) int r = 1;
  (void)r;
  try {
  } catch (alignas(16) int e) { // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
  }
}
enum alignas(8) E { A };
template <class T> alignas(16) void ft1(T);
template <class T> alignas(16) void ft2(T) {}
void use() { ft2(1); }
