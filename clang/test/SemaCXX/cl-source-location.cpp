// The positions cl 19.44 gives __builtin_LINE and __builtin_COLUMN in a default
// argument, which is what std::source_location::current() reports: the name of
// the function called, the '(' or '{' of a constructor call, the start of a
// macro. Every value here was printed by cl.
// RUN: %clang_cl /c /Zs /std:c++20 -Xclang -verify=cl -- %s
// RUN: %clang_cl /c /Zs /std:c++latest -Xclang -verify=cl -- %s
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

// Captures are evaluated in the constructor of the closure, at the '}' of the
// lambda, unless the initializer names an automatic variable or a member of a
// class; a constructor called there with parentheses or braces stays at them.
struct W {
  int l, c;
  const char *f, *s;
  static constexpr W cur(int l = __builtin_LINE(), int c = __builtin_COLUMN(),
                         const char *f = __builtin_FUNCTION(),
                         const char *s = __builtin_FUNCSIG()) {
    return {l, c, f, s};
  }
};
constexpr W u(W x = W::cur()) { return x; }
constexpr W wi(int, W x = W::cur()) { return x; }
struct K {
  W v;
  constexpr K(W x = W::cur()) : v(x) {}
  constexpr K(int, W x = W::cur()) : v(x) {}
};
struct Copied {
  W v;
  constexpr Copied(W x = W::cur()) : v(x) {}
  constexpr Copied(const Copied &, W x = W::cur()) : v(x) {}
};
constexpr bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
constexpr bool is(W x, int l, int c, const char *f, const char *s) {
  return x.l == l && x.c == c && eq(x.f, f) && eq(x.s, s);
}
void Captured() {
  constexpr Copied o;
  constexpr int n = 1;
#line 500
  constexpr W a = [x = u()] { return x; }();
  constexpr W b = [x = K(1)] { return x.v; }();
  constexpr W d = [x = wi(n)] { return x; }();
  constexpr W e = [x = W::cur()] { return x; }();
  constexpr W f = [x = o] { return x.v; }();
  constexpr W g = [y = n, x = u()] { return x; }();
  constexpr W h = [x = [y = u()] { return y; }()] { return x; }();
  constexpr W i = [x = u()
  ] {
    return x;
  }();
  static_assert(is(a, 500, 41, "<lambda_1>", "__cdecl Captured::<lambda_1>::<lambda_1>(void)"));
  static_assert(is(b, 501, 25, "<lambda_2>", "__cdecl Captured::<lambda_2>::<lambda_2>(void)"));
  static_assert(is(d, 502, 24, "Captured", "void __cdecl Captured(void)"));
  static_assert(is(e, 503, 27, "Captured", "void __cdecl Captured(void)"));
  static_assert(is(f, 504, 41, "<lambda_5>", "__cdecl Captured::<lambda_5>::<lambda_5>(const struct Copied &) noexcept(false)"));
  static_assert(is(g, 505, 48, "<lambda_6>", "__cdecl Captured::<lambda_6>::<lambda_6>(int) noexcept(false)"));
  static_assert(is(h, 506, 46, "<lambda_7>", "__cdecl Captured::<lambda_7>::<lambda_7>(void)"));
  static_assert(is(i, 510, 3, "<lambda_9>", "__cdecl Captured::<lambda_9>::<lambda_9>(void)"));
}
template <class T> void CapturedInTemplate(T) {
#line 600
  constexpr W a = [x = u()] { return x; }();
  constexpr W b = [](W x = u()) { return x; }();
  constexpr W c = wi(T());
  static_assert(is(a, 600, 41, "<lambda_1>", "__cdecl CapturedInTemplate::<lambda_1>::<lambda_1>(void)"));
  static_assert(is(b, 601, 46, "CapturedInTemplate", "void __cdecl CapturedInTemplate<int>(int)"));
  static_assert(is(c, 602, 19, "CapturedInTemplate", "void __cdecl CapturedInTemplate<int>(int)"));
}
template void CapturedInTemplate(int);
#line 650
struct InMember {
  W a = [x = u()] { return x; }();
};
constexpr InMember im;
static_assert(is(im.a, 651, 31, "<lambda_1_>", "__cdecl InMember::<lambda_1_>::<lambda_1_>(void)"));

// A reference to a temporary: the '=' or '(' of the variable, the start of a
// cast to the reference type.
#line 700
constexpr const K &r1 = 1;
constexpr const K &r2(1);
constexpr const K &&r3   =   1;
constexpr const K &r4 = static_cast<const K &>(1);
constexpr const K &r5 = (const K &)1;
constexpr const K &r6
    =
    1;
static_assert(at({r1.v.l, r1.v.c}, 700, 23));
static_assert(at({r2.v.l, r2.v.c}, 701, 22));
static_assert(at({r3.v.l, r3.v.c}, 702, 26));
static_assert(at({r4.v.l, r4.v.c}, 703, 25));
static_assert(at({r5.v.l, r5.v.c}, 704, 25));
static_assert(at({r6.v.l, r6.v.c}, 706, 5));
template <class T> void References() {
#line 800
  static constexpr const K &r1 = 1;
  static constexpr const T &r2 = 1;
  static constexpr const K &r3(1);
  static constexpr const T &r4(1);
  constexpr T r5{1};
  static_assert(at({r1.v.l, r1.v.c}, 800, 32));
  static_assert(at({r2.v.l, r2.v.c}, 801, 32));
  static_assert(at({r3.v.l, r3.v.c}, 802, 31));
  static_assert(at({r4.v.l, r4.v.c}, 803, 31));
  static_assert(at({r5.v.l, r5.v.c}, 804, 17));
}
template void References<K>();

// The same through an immediate function, as std::source_location::current().
struct Loc {
  int l, c;
  const char *s;
  static consteval Loc current(int l = __builtin_LINE(),
                               int c = __builtin_COLUMN(),
                               const char *s = __builtin_FUNCSIG()) {
    return {l, c, s};
  }
};
constexpr Loc here(Loc x = Loc::current()) { return x; }
constexpr bool isLoc(Loc x, int l, int c, const char *s) {
  return x.l == l && x.c == c && eq(x.s, s);
}
template <class T> void Immediate() {
#line 900
  constexpr Loc a = [x = here()] { return x; }();
  constexpr Loc b = [x = Loc::current()] { return x; }();
  static_assert(isLoc(a, 900, 46, "__cdecl Immediate::<lambda_1>::<lambda_1>(void)"));
  static_assert(isLoc(b, 901, 31, "void __cdecl Immediate<int>(void)"));
}
template void Immediate<int>();
struct ImmediateMember {
  Loc a = [x = here()] { return x; }();
};
constexpr ImmediateMember imm;
static_assert(isLoc(imm.a, 907, 36, "__cdecl ImmediateMember::<lambda_2_>::<lambda_2_>(void)"));

// The default member initializers of an aggregate that a capture constructs have
// no position, those of one used on the way that of the capture. A default
// argument written in the braces stays there, in the constructor of the closure.
// The same in a generic lambda, in a template, in a member of a member and for
// what such an initializer calls without a constructor of its own.
struct Ag {
  int n;
  W w = W::cur();
  const char *file = __builtin_FILE();
};
struct AgU {
  int n;
  W w = u();
};
struct AgN {
  int n;
  Ag in;
};
template <class T> struct AgT {
  T n;
  W w = W::cur();
};
constexpr W fa(Ag a) { return a.w; }
void Aggregates() {
  constexpr int n = 1;
#line 1000
  constexpr W a = [x = Ag{1}] { return x.w; }();
  constexpr W b = [x = fa(Ag{1})] { return x; }();
  constexpr W c = [x = Ag{1, u()}] { return x.w; }();
  constexpr W d = [x = (Ag{1})] { return x.w; }();
  constexpr W e = [x = n ? Ag{1} : Ag{2}] { return x.w; }();
  constexpr W f = [x = Ag{n}] { return x.w; }();
  constexpr const char *g = [x = Ag{1}] { return x.file; }();
  constexpr W h = [x = Ag{1}](auto) { return x.w; }(1);
  constexpr W i = [x = (Ag{1}, 0, Ag{2})] { return x.w; }();
  constexpr W j = [x = 1 ? Ag{1} : Ag{2}] { return x.w; }();
  constexpr W k = [x = AgU{1}] { return x.w; }();
  constexpr W l = [x = AgN{}] { return x.in.w; }();
  static_assert(is(a, 0, 0, "<lambda_1>", "__cdecl Aggregates::<lambda_1>::<lambda_1>(void)"));
  static_assert(is(b, 1001, 47, "<lambda_2>", "__cdecl Aggregates::<lambda_2>::<lambda_2>(void)"));
  static_assert(is(c, 1002, 30, "<lambda_3>", "__cdecl Aggregates::<lambda_3>::<lambda_3>(void)"));
  static_assert(is(d, 0, 0, "<lambda_4>", "__cdecl Aggregates::<lambda_4>::<lambda_4>(void)"));
  static_assert(is(e, 0, 0, "Aggregates", "void __cdecl Aggregates(void)"));
  static_assert(is(f, 0, 0, "Aggregates", "void __cdecl Aggregates(void)"));
  static_assert(eq(g, ""));
  static_assert(is(h, 0, 0, "<lambda_8>", "__cdecl Aggregates::<lambda_8>::<lambda_8>(void)"));
  static_assert(is(i, 0, 0, "<lambda_9>", "__cdecl Aggregates::<lambda_9>::<lambda_9>(void)"));
  static_assert(is(j, 0, 0, "<lambda_10>", "__cdecl Aggregates::<lambda_10>::<lambda_10>(void)"));
  static_assert(is(k, 0, 0, "<lambda_11>", "__cdecl Aggregates::<lambda_11>::<lambda_11>(void)"));
  static_assert(is(l, 0, 0, "<lambda_12>", "__cdecl Aggregates::<lambda_12>::<lambda_12>(void)"));
}
template <class T>
void AggregatesTemplate() {
#line 1050
  constexpr W a = [x = Ag{1}] { return x.w; }();
  constexpr W b = [x = AgT<T>{1}] { return x.w; }();
  constexpr W c = [x = Ag{1}](T) { return x.w; }(T{});
  constexpr W d = [x = (Ag{1})] { return x.w; }();
  static_assert(is(a, 0, 0, "<lambda_1>", "__cdecl AggregatesTemplate::<lambda_1>::<lambda_1>(void)"));
  static_assert(is(b, 0, 0, "<lambda_2>", "__cdecl AggregatesTemplate::<lambda_2>::<lambda_2>(void)"));
  static_assert(is(c, 0, 0, "<lambda_3>", "__cdecl AggregatesTemplate::<lambda_3>::<lambda_3>(void)"));
  static_assert(is(d, 0, 0, "<lambda_4>", "__cdecl AggregatesTemplate::<lambda_4>::<lambda_4>(void)"));
}
void AggregatesTemplates() { AggregatesTemplate<int>(); }

// The implicit constructor of a local class: cl parses the body of a member
// function late and gives the first token of the line that has the '}'.
struct Late {
  static void m() {
#line 1100
    struct A { K k; };
    struct B {
      K k; int i = 0; };
    struct C {
      K k;
    };
    constexpr A a;
    constexpr B b;
    constexpr C c;
    static_assert(at({a.k.v.l, a.k.v.c}, 1100, 5));
    static_assert(at({b.k.v.l, b.k.v.c}, 1102, 7));
    static_assert(at({c.k.v.l, c.k.v.c}, 1105, 5));
  }
#line 1200
  template <class T> static void t() {
    struct A { K k; };
    constexpr A a;
    static_assert(at({a.k.v.l, a.k.v.c}, 1200, 22));
  }
};
template void Late::t<int>();
template <class T> struct LateTemplate {
  static void m() {
#line 1300
    struct A { K k; };
    constexpr A a;
    static_assert(at({a.k.v.l, a.k.v.c}, 1300, 21));
  }
};
template struct LateTemplate<int>;
void NotLate() {
#line 1400
  struct A { K k; };
  constexpr A a;
  static_assert(at({a.k.v.l, a.k.v.c}, 1400, 19));
}

// What a default member initializer uses is where it is written when the initializer
// is itself a construction with a type name and braces or parentheses, in every
// holder and context; otherwise it is at the position of the use, a called
// constructor's own default argument included. Inside a default argument or a
// capture initializer that is not the construction itself, everything is at that
// default argument or that capture. A builtin that is where it was written reports
// the '(' of its call. The line directive keeps the numbers of this part equal to
// the file's: cl reports a place where something is written through it.
#line 316
struct Q { W v; constexpr Q(W x = W::cur()) : v(x) {} };
constexpr W kv(K k) { return k.v; }
struct Braced { int n; W w = W{u()}; };
constexpr W fb(Braced b) { return b.w; }
struct BracedParen { int n; W w = (W{u()}); };
struct BraceMember { int n; L w{u().l, u().c}; };
struct BracedBuiltin { int n; L w = L{__builtin_LINE(), __builtin_COLUMN()}; };
struct BracedQ { int n; Q w = Q{}; };
struct BracedQParen { int n; Q w = (Q()); };
struct CtorInPlain { int n; W w = K{1}.v; };
struct CallInPlain { int n; W w = kv(K{1}); };
struct Nested { int n; W w = fb(Braced{1}); };
struct NestedBraced { int n; W w = W{fb(Braced{1})}; };
struct CtorBraced { W w = W{u()}; constexpr CtorBraced(int) {} };
struct CtorPlain { W w = u(); constexpr CtorPlain(int) {} };
template <class T> struct BracedT { T n; W w = W{u()}; };
constexpr W defarg(W x = fb(Braced{1})) { return x; }
constexpr Braced bg{1};
constexpr BracedBuiltin bb{1};
constexpr BracedQ bq{1};
constexpr BracedQParen bqp{1};
constexpr BraceMember bm{1};
constexpr CtorBraced cb{1};
constexpr CtorPlain cp{1};
constexpr CtorInPlain c1{1};
constexpr CallInPlain c2{1};
constexpr Nested c3{1};
constexpr NestedBraced c4{1};
static_assert(is(bg.w, 318, 32, "", ""));
static_assert(at(bb.w, 322, 73));
static_assert(at(L{bq.w.v.l, bq.w.v.c}, 323, 32));
static_assert(at(L{bqp.w.v.l, bqp.w.v.c}, 324, 38));
static_assert(at(bm.w, 337, 27));
static_assert(is(cb.w, 329, 29, "CtorBraced", "__cdecl CtorBraced::CtorBraced(int)"));
static_assert(is(cp.w, 330, 31, "CtorPlain", "__cdecl CtorPlain::CtorPlain(int)"));
static_assert(is(c1.w, 340, 27, "", ""));
static_assert(is(c2.w, 341, 27, "", ""));
static_assert(is(c3.w, 342, 22, "", ""));
static_assert(is(c4.w, 318, 32, "", ""));
static_assert(is(defarg(), 355, 18, "", ""));
void BracedFn() {
  constexpr Braced f{1};
  constexpr BracedParen fp{1};
  constexpr CtorInPlain fc1{1};
  constexpr CtorInPlain fc2{1};
  static_assert(is(f.w, 318, 32, "BracedFn", "void __cdecl BracedFn(void)"));
  static_assert(is(fp.w, 320, 38, "BracedFn", "void __cdecl BracedFn(void)"));
  static_assert(is(fc1.w, 359, 30, "BracedFn", "void __cdecl BracedFn(void)"));
  static_assert(is(fc2.w, 360, 30, "BracedFn", "void __cdecl BracedFn(void)"));
}
void BracedCaptured() {
  constexpr W c = [y = fb(Braced{1})] { return y; }();
  constexpr W d = [y = CtorInPlain{1}] { return y.w; }();
  constexpr W g = [y = Nested{1}] { return y.w; }();
  static_assert(is(c, 367, 51, "<lambda_1>", "__cdecl BracedCaptured::<lambda_1>::<lambda_1>(void)"));
  static_assert(is(d, 0, 0, "<lambda_2>", "__cdecl BracedCaptured::<lambda_2>::<lambda_2>(void)"));
  static_assert(is(g, 0, 0, "<lambda_3>", "__cdecl BracedCaptured::<lambda_3>::<lambda_3>(void)"));
}
static_assert(__builtin_COLUMN() == 31);
