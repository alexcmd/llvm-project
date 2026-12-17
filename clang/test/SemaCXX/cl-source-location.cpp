// The positions cl 19.44 gives __builtin_LINE and __builtin_COLUMN in a default
// argument, which is what std::source_location::current() reports: the name of
// the function called, the '(' or '{' of a constructor call, the start of a
// macro. Every value here was printed by cl.
// RUN: %clang_cl /c /Zs /std:c++20 -Xclang -verify=cl -- %s
// cl-no-diagnostics

struct L {
  int l, c;
  static constexpr L cur(int l = __builtin_LINE(),
                         int c = __builtin_COLUMN()) { return {l, c}; }
};
struct B {
  L v;
  constexpr B(L x = L::cur()) : v(x) {}
  constexpr B(int, L x = L::cur()) : v(x) {}
};
constexpr L f(L x = L::cur()) { return x; }
constexpr bool at(L x, int l, int c) { return x.l == l && x.c == c; }
namespace ns { constexpr L g(L x = L::cur()) { return x; } }

#line 100
static_assert(at(f(), 100, 18));
static_assert(at(L::cur(), 101, 21));
static_assert(at(ns::g(), 102, 22));
static_assert(at((f)(), 103, 19));
static_assert(at(B().v, 104, 19));
static_assert(at(B{1}.v, 105, 19));

#define CALL() f()
#line 200
static_assert(at(CALL(
                   ), 200, 18));
static_assert(at(ns::
                   g(), 203, 20));

#line 300
struct Implicit {
  L a = f();
  B b;
  B c = B();
  B d{1};
};
struct Written {
  L a = f();
  B b;
  B c = B();
  constexpr Written()
  {
  }
};
struct Derived : B {
  using B::B;
};
#line 400
constexpr Implicit i;
static_assert(at(i.a, 305, 1) && at(i.b.v, 305, 1));
static_assert(at(i.c.v, 303, 10) && at(i.d.v, 304, 6));
constexpr Written w;
static_assert(at(w.a, 310, 3) && at(w.b.v, 311, 3) && at(w.c.v, 309, 10));
constexpr Derived d;
static_assert(at(d.v, 316, 1));
constexpr Implicit agg{};
static_assert(at(agg.a, 407, 24) && at(agg.b.v, 407, 23));
