// MSVC promotes a bit-field as any other value of its declared type, whatever
// its width (cl 19.51, the same in /std:c++14 .. latest, /permissive-, /Za).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-compatibility -fms-compatibility-version=19.51 -std=c++17 -fsyntax-only -verify=ms %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-compatibility -fms-compatibility-version=19.51 -std=c++20 -fsyntax-only -verify=ms %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -fms-extensions -std=c++17 -fsyntax-only -verify=std -DSTD %s
// std-no-diagnostics

struct G {
  unsigned u5 : 5;
  unsigned u31 : 31;
  unsigned long l5 : 5;
  unsigned __int64 q5 : 5;
  unsigned __int64 q32 : 32;
  __int64 s5 : 5;
  unsigned short h5 : 5;
  unsigned char c3 : 3;
  bool b1 : 1;
  int i5 : 5;
} g;

#ifdef STD
static_assert(__is_same(decltype(+g.u5), int));
static_assert(__is_same(decltype(g.q5 + 1), int));
#else
static_assert(__is_same(decltype(+g.u5), unsigned));
static_assert(__is_same(decltype(+g.u31), unsigned));
static_assert(__is_same(decltype(g.u5 << 1), unsigned));
static_assert(__is_same(decltype(~g.u5), unsigned));
static_assert(__is_same(decltype(true ? g.u5 : 1), unsigned));
static_assert(__is_same(decltype(+g.l5), unsigned long));
static_assert(__is_same(decltype(g.q5 + 1), unsigned __int64));
static_assert(__is_same(decltype(+g.q32), unsigned __int64));
static_assert(__is_same(decltype(+g.s5), __int64));
static_assert(sizeof(+g.q5) == 8);
#endif
// The promotion of the declared type stays.
static_assert(__is_same(decltype(+g.h5), int));
static_assert(__is_same(decltype(+g.c3), int));
static_assert(__is_same(decltype(+g.b1), int));
static_assert(__is_same(decltype(+g.i5), int));

constexpr bool below() {
  G x{};
  x.u5 = 1;
  return x.u5 - 4 < 0;
}
#ifdef STD
static_assert(below());
#else
static_assert(!below());
#endif

void f(int);    // ms-note 3 {{candidate function}}
void f(double); // ms-note 3 {{candidate function}}
void calls() {
  f(g.u5); // ms-error {{call to 'f' is ambiguous}}
  f(g.q5); // ms-error {{call to 'f' is ambiguous}}
  f(g.s5); // ms-error {{call to 'f' is ambiguous}}
  f(g.h5);
  f(g.c3);
  f(g.b1);
  f(g.i5);
}
