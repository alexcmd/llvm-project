// CL-C4244: cl 19.51 (observed) reports C4244 at three levels: floating to
// integer, a constant too, and int or long to float, 64 bits to any floating
// type (2); double to float, and an integer narrowing from short, wchar_t, long
// or 64 bits (3); from int or unsigned, long double to double (4). An integer by the width of its
// value (i & 0xff fits a char), the conversion to a floating type by the type
// alone. 64 to 32 bits is -Wshorten-int64-to-32. Silent: an operand of an
// arithmetic operator or a comparison, a ?: arm, a constant, a bit-field read
// as such (in an operator it counts by its declared type, not its width),
// an integer assigned to a bit-field, a default argument, %= &= |= ^= <<= >>=.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W1 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 -Xclang -verify=l2 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 -Xclang -verify=l2,l3,s -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Xclang -verify=l2,l3,s,l4 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /wd4244 -Xclang -verify=none -- %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /Zs /W1 /we4244 -- %s 2>&1 | FileCheck --check-prefix=WE %s
// WE: error: conversion from 'double' to 'int', possible loss of data [-Werror,-Wmicrosoft-float-int-conversion-loss]
// WE: error: conversion from 'double' to 'float', possible loss of data [-Werror,-Wmicrosoft-narrowing-conversion-loss]
// WE: error: conversion from 'int' to 'char', possible loss of data [-Werror,-Wmicrosoft-int-conversion-loss]
// Without the cl rules: none of them.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -Wno-literal-conversion -Wmicrosoft-float-int-conversion-loss -Wmicrosoft-narrowing-conversion-loss -Wmicrosoft-int-conversion-loss -verify=none %s
// clang's own warning, when it is named.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /Zs /W4 -Wfloat-conversion -- %s 2>&1 | FileCheck --check-prefix=NAMED %s
// NAMED: warning: implicit conversion turns floating-point number into integer: 'double' to 'int' [-Wfloat-conversion]

// none-no-diagnostics

extern int vi; extern unsigned vu; extern short vs; extern char vc;
extern long vl; extern long long vll; extern double vd; extern float vf;
extern long double vld; extern wchar_t vw; extern bool vb;
enum E { E0 }; extern E ve;
struct B { int n : 4; short s : 9; long long l : 40; }; extern B b;
void ti(int); void tf(float); void tc(char);

// Level 2.
int a1 = vd; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
float a2 = vd; // l3-warning {{conversion from 'double' to 'float', possible loss of data}}
char a3 = vi; // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
int a4 = 1.5; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
int a5 = 2.0; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
float a6 = vi; // l2-warning {{conversion from 'int' to 'float', possible loss of data}}
float a7 = vu; // l2-warning {{conversion from 'unsigned int' to 'float', possible loss of data}}
float a8 = vl; // l2-warning {{conversion from 'long' to 'float', possible loss of data}}
double a9 = vll; // l2-warning {{conversion from 'long long' to 'double', possible loss of data}}
float a10 = ve; // l2-warning {{conversion from 'E' to 'float', possible loss of data}}
int a11 = vld; // l2-warning {{conversion from 'long double' to 'int', possible loss of data}}
float a12 = vi & 1; // l2-warning {{conversion from 'int' to 'float', possible loss of data}}
void args() {
  ti(vd); // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
  tf(vi); // l2-warning {{conversion from 'int' to 'float', possible loss of data}}
  tf(vd); // l3-warning {{conversion from 'double' to 'float', possible loss of data}}
  tc(vi); // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
}
int ret() { return vd; } // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
struct M {
  int i;
  short s = vi; // l4-warning {{conversion from 'int' to 'short', possible loss of data}}
  M() : i(vd) {} // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
  M(int) : i(0) {}
};
// A ?: once, as a whole.
int c1 = vb ? 1.0 : 2.0; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
float c2 = vb ? vi : 1; // l2-warning {{conversion from 'int' to 'float', possible loss of data}}
void comp() {
  vi += vd; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
  vi *= 1.5; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
  vf += vd; // l3-warning {{conversion from 'double' to 'float', possible loss of data}}
  vs += vi; // l4-warning {{conversion from 'int' to 'short', possible loss of data}}
  vs -= vl; // l3-warning {{conversion from 'long' to 'short', possible loss of data}}
  b.n = vd; // l2-warning {{conversion from 'double' to 'int', possible loss of data}}
  b.s += vi; // l4-warning {{conversion from 'int' to 'short', possible loss of data}}
}

// Level 3 and 4: by the width of the value.
char n1 = vs; // l3-warning {{conversion from 'short' to 'char', possible loss of data}}
char n2 = vw; // l3-warning {{conversion from 'wchar_t' to 'char', possible loss of data}}
short n3 = vl; // l3-warning {{conversion from 'long' to 'short', possible loss of data}}
short n4 = vll; // l3-warning {{conversion from 'long long' to 'short', possible loss of data}}
int n5 = vll; // s-warning {{implicit conversion loses integer precision}}
unsigned char n6 = vi & 0x1ff; // l4-warning {{conversion from 'int' to 'unsigned char', possible loss of data}}
unsigned char n7 = vu >> 23; // l4-warning {{conversion from 'unsigned int' to 'unsigned char', possible loss of data}}
short n8 = vu; // l4-warning {{conversion from 'unsigned int' to 'short', possible loss of data}}
double n10 = vld; // l4-warning {{conversion from 'long double' to 'double', possible loss of data}}
short n9 = ve; // l4-warning {{conversion from 'E' to 'short', possible loss of data}}

// CL-BITFIELD-BY-TYPE: a bit-field in an operator, by its declared type.
char f1 = b.n + 1; // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
char f2 = b.s + 1; // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
char f3 = (vi++, b.n); // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
char f4 = ++b.n; // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
char f5 = vb ? b.n : 1; // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
short f6 = ~b.l; // l3-warning {{conversion from 'long long' to 'short', possible loss of data}}
int f7 = b.l + 1; // s-warning {{implicit conversion loses integer precision}}
char f8 = b.n & 7;
void fc() { vc += b.n; } // l4-warning {{conversion from 'int' to 'char', possible loss of data}}

// Silent.
unsigned char o1 = vi & 0xff;
unsigned char o2 = vu >> 24;
unsigned char o3 = vu % 256;
int o4 = vll % 0x100000000ll;
float o5 = vs;
double o6 = vi;
float o7 = 0.1f;
double o8 = 0.1L;
char o9 = 'a' + 1;
bool o10 = vd;
int o11 = b.l;
char o12 = b.n;
char o16 = ((b.n));
float o13 = vb ? vi : vf;
float o14 = vf + vi;
bool o15 = vf < vi;
void def(char c = vi, int d = vd, int e = vll);
void silent() {
  vf *= vi;
  b.n = vll;
  b.s = vi;
  b.n = vb ? vll : 1;
  vs |= vi; vs &= vi; vs ^= vi; vs %= vi; vs <<= vi; vs >>= vi;
  vi |= vll; vi &= vll; vi ^= vll; vi %= vll;
  vi = (int)vd;
  vc = static_cast<char>(vi);
  def();
}
template <class T> void unused(T) { char c = vi; (void)c; }
// In a template when it is instantiated, once.
template <class T> void used(T) { char c = vi; (void)c; } // l4-warning {{conversion from 'int' to 'char', possible loss of data}}
void inst() { used(1); used(1.0); } // l4-note {{in instantiation of}}
