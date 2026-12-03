// CL-C4996-PER-LINE: cl 19.44 (observed) reports C4996 once per source line,
// whatever is deprecated; a macro counts on the line of its use.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -verify %s

[[deprecated]] int a; // expected-note 4 {{marked deprecated here}}
[[deprecated]] int b; // expected-note {{marked deprecated here}}
[[deprecated]] int f(); // expected-note {{marked deprecated here}}
int g1() { return a + a + b; } // expected-warning {{'a' is deprecated}}
int g2() { return f() + f(); } // expected-warning {{'f' is deprecated}}
#define A a
int g3() { return A + A; } // expected-warning {{'a' is deprecated}}
int g4() { return a + // expected-warning {{'a' is deprecated}}
  a; } // expected-warning {{'a' is deprecated}}
template <class T> int t() { return b; } // expected-warning {{'b' is deprecated}}
int x = t<int>() + t<char>();
