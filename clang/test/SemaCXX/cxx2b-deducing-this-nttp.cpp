// RUN: %clang_cc1 -std=c++23 -triple x86_64-pc-windows-msvc -fms-compatibility -fms-extensions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -triple x86_64-unknown-linux-gnu -fsyntax-only -verify %s
// expected-no-diagnostics

// F194: the address of an explicit object member function as a template
// argument, used in an instantiation.
struct Ex {
  constexpr int c(this const Ex &, int i) { return 10 + i; }
  template <class S> constexpr int t(this S &&, int i) { return 20 + i; }
  static constexpr int s(const Ex &, int i) { return 30 + i; }
  constexpr int n(int i) const { return 40 + i; }
};

template <auto P> struct W {
  static int v;
  static constexpr int call(const Ex &e) { return P(e, 1); }
};
template <auto P> int W<P>::v = 1;
template <auto P> constexpr auto V = P;
template <int (*P)(const Ex &, int)> constexpr int f(const Ex &e) {
  return (*P)(e, 2) + V<P>(e, 0);
}
template <auto P> constexpr int m(const Ex &e) { return (e.*P)(1); }

int use = W<&Ex::c>::v;
constexpr Ex e;
static_assert(W<&Ex::c>::call(e) == 11);
static_assert(W<&Ex::t<const Ex &>>::call(e) == 21);
static_assert(W<&Ex::s>::call(e) == 31);
static_assert(f<&Ex::c>(e) == 22);
static_assert(m<&Ex::n>(e) == 41);
static_assert(__is_same(decltype(V<&Ex::c>), int (*const)(const Ex &, int)));
