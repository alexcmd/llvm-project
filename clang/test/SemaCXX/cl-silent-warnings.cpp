// Warnings of clang where cl 19.51 (observed) is silent at /W4: a printf
// argument of type long for int and the reverse, a non-literal format,
// sizeof(a)/sizeof(x) with another type, an unused function that is inline, in an
// unnamed namespace or only named in an unevaluated operand, static_assert
// without a message and 'typename' of a template template parameter before C++17.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /std:c++14 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /TC -DC -Xclang -verify=none -- %s

// none-no-diagnostics

#ifdef C
#define EXT
#else
#define EXT extern "C"
#endif
EXT int printf(const char *, ...);
extern int vi; extern long vl; extern unsigned vu; extern unsigned long vul;
extern double vd; extern const char *fmt; extern long long vll;
void f() {
  printf("%d %u %x", vl, vl, vul);
  printf("%ld %lu %08lx", vi, vu, vi);
  printf(fmt);
  short a[8];
  a[0] = 0;
  vul = (unsigned long)(sizeof(a) / sizeof(int));
}
static int unused1() { return 1; } // cl-warning {{unused function 'unused1'}}
#ifndef C
void g() {
  printf("%d", vd); // cl-warning {{format specifies type 'int' but the argument has type 'double'}}
  printf("%d", vll); // cl-warning {{format specifies type 'int' but the argument has type 'long long'}}
}
static inline int unused2() { return 1; }
namespace { int unused3() { return 1; } }
static int named() { return 1; }
int n = sizeof(named());
static int undefined();
static_assert(sizeof(int) == 4);
template <template <class> typename TT> struct X {};
#endif
