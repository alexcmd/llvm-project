// CL-C4244 in C (cl 19.51, observed): as in C++, but an enumeration is
// converted silently both ways, and an assignment to a bit-field is reported by
// its declared type, so is a bit-field read as such.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c17 -fsyntax-only -Wshorten-int64-to-32 -Wmicrosoft-float-int-conversion-loss -Wmicrosoft-narrowing-conversion-loss -Wmicrosoft-int-conversion-loss -verify %s

extern int vi; extern double vd; extern long long vll; extern _Bool vb;
enum E { E0 }; extern enum E ve;
struct B { int n : 4; short s : 9; long long l : 20; }; extern struct B b;
void f(void) {
  int a = vd; // expected-warning {{conversion from 'double' to 'int', possible loss of data}}
  float c = vd; // expected-warning {{conversion from 'double' to 'float', possible loss of data}}
  char d = vi; // expected-warning {{conversion from 'int' to 'char', possible loss of data}}
  float e = vi; // expected-warning {{conversion from 'int' to 'float', possible loss of data}}
  int g = vll; // expected-warning {{implicit conversion loses integer precision}}
  short h = ve;
  ve = vll;
  b.n = vll; // expected-warning {{implicit conversion loses integer precision}}
  b.s = vi; // expected-warning {{conversion from 'int' to 'short', possible loss of data}}
  b.n = vi;
  d = b.n; // expected-warning {{conversion from 'int' to 'char', possible loss of data}}
  d = b.n + 1; // expected-warning {{conversion from 'int' to 'char', possible loss of data}}
  g = b.l; // expected-warning {{implicit conversion loses integer precision}}
  a |= vll;
  (void)a; (void)c; (void)d; (void)e; (void)g; (void)h;
}
