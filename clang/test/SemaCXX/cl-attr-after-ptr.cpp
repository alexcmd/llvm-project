// CL-ATTR-AFTER-PTR: cl 19.44 (observed) applies [[...]] after the '*', '&',
// '&&' or '::*' of a declarator to the declared entity and to those of the
// declarators after it, as if it were written before the declaration.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -fcxx-exceptions -fexceptions -std=c++20 -Wunused-variable -Wunused-parameter -fsyntax-only -verify=cl %s
// RUN: not %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -std=c++20 -fsyntax-only %s 2>&1 | FileCheck --check-prefix=STD %s
// RUN: not %clang_cc1 -triple x86_64-linux-gnu -fms-cl-rules -fcxx-exceptions -fexceptions -std=c++20 -fsyntax-only %s 2>&1 | FileCheck --check-prefix=STD %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++14 -DOLD -fsyntax-only -verify=old %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -DOLD -DOLD17 -fsyntax-only -verify=old17 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -x c -std=c17 -DINC -fsyntax-only -verify=c17 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -x c -std=c23 -DINC -fsyntax-only -verify=c23 %s

#if defined(OLD)
#ifndef OLD17
int * [[maybe_unused]] mu; // old-warning {{attribute [[maybe_unused]] requires at least '/std:c++17'; ignored}}
int smu = sizeof(int * [[maybe_unused]]); // old-warning {{attribute [[maybe_unused]] requires at least '/std:c++17'; ignored}}
using umu = int * [[maybe_unused]];
#endif
int * [[likely]] lk; // old-warning {{attribute [[likely]] requires at least '/std:c++20'; ignored}} old17-warning {{attribute [[likely]] requires at least '/std:c++20'; ignored}}
int * [[deprecated]] od; // old-note {{explicitly marked deprecated here}} old17-note {{explicitly marked deprecated here}}
int useod() { return *od; } // old-warning {{'od' is deprecated}} old17-warning {{'od' is deprecated}}

#elif defined(INC)
struct S { void * [[deprecated("x")]] p; }; // c17-error {{'deprecated' attribute cannot be applied to types}} c23-warning {{attributes are ignored in this context}}
int u(struct S *s) { return s->p != 0; }

#else
// STD: error: 'deprecated' attribute cannot be applied to types
struct S { int m; int k(int); };
int x;
int fn(int);

// Variables; references, pointers to members, functions and pointers; the
// place of the qualifiers.
int * [[deprecated("x")]] v1; // cl-note {{explicitly marked deprecated here}}
int u1() { return *v1; } // cl-warning {{'v1' is deprecated: x}}
int & [[deprecated]] v2 = x; // cl-note {{explicitly marked deprecated here}}
int u2() { return v2; } // cl-warning {{'v2' is deprecated}}
int && [[deprecated]] v3 = 1; // cl-note {{explicitly marked deprecated here}}
int u3() { return v3; } // cl-warning {{'v3' is deprecated}}
int S::* [[deprecated]] v4; // cl-note {{explicitly marked deprecated here}}
int u4(S &s) { return s.*v4; } // cl-warning {{'v4' is deprecated}}
int (* [[deprecated]] v5)(int); // cl-note {{explicitly marked deprecated here}}
int u5() { return v5(1); } // cl-warning {{'v5' is deprecated}}
int (S::* [[deprecated]] v6)(int); // cl-note {{explicitly marked deprecated here}}
int u6(S &s) { return (s.*v6)(1); } // cl-warning {{'v6' is deprecated}}
int * [[deprecated]] * v7; // cl-note {{explicitly marked deprecated here}}
int u7() { return **v7; } // cl-warning {{'v7' is deprecated}}
int ** [[deprecated]] v8; // cl-note {{explicitly marked deprecated here}}
int u8() { return **v8; } // cl-warning {{'v8' is deprecated}}
int * [[deprecated]] const v9 = 0; // cl-note {{explicitly marked deprecated here}}
int u9() { return *v9; } // cl-warning {{'v9' is deprecated}}
int * [[deprecated]] __restrict v10; // cl-note {{explicitly marked deprecated here}}
int u10() { return *v10; } // cl-warning {{'v10' is deprecated}}
int * [[deprecated]] v11[3]; // cl-note {{explicitly marked deprecated here}}
int u11() { return *v11[0]; } // cl-warning {{'v11' is deprecated}}
int (* [[deprecated]] v12)[3]; // cl-note {{explicitly marked deprecated here}}
int u12() { return (*v12)[0]; } // cl-warning {{'v12' is deprecated}}
auto * [[deprecated]] v13 = &x; // cl-note {{explicitly marked deprecated here}}
int u13() { return *v13; } // cl-warning {{'v13' is deprecated}}
int * [[deprecated, maybe_unused]] v14; // cl-note {{explicitly marked deprecated here}}
int u14() { return *v14; } // cl-warning {{'v14' is deprecated}}
int * [[maybe_unused]] [[deprecated]] v15; // cl-note {{explicitly marked deprecated here}}
int u15() { return *v15; } // cl-warning {{'v15' is deprecated}}

// Several declarators: that one and those after it.
int *m1, * [[deprecated]] m2, *m3, m4; // cl-note 3 {{explicitly marked deprecated here}}
int um() {
  return *m1 +
         *m2 + // cl-warning {{'m2' is deprecated}}
         *m3 + // cl-warning {{'m3' is deprecated}}
         m4;   // cl-warning {{'m4' is deprecated}}
}
int * [[deprecated]] m5(int * [[deprecated]]), m6; // cl-note 2 {{explicitly marked deprecated here}}
int um2() {
  return *m5(0) + // cl-warning {{'m5' is deprecated}}
         m6;      // cl-warning {{'m6' is deprecated}}
}

// Members.
struct Q {
  void * [[deprecated]] f1; // cl-note {{explicitly marked deprecated here}}
  void (* [[deprecated]] f2)(int); // cl-note {{explicitly marked deprecated here}}
  int *f3, * [[deprecated]] f4, *f5; // cl-note 2 {{explicitly marked deprecated here}}
  static int * [[deprecated]] f6; // cl-note {{explicitly marked deprecated here}}
  int * [[deprecated]] g1(); // cl-note {{explicitly marked deprecated here}}
  virtual int & [[deprecated]] g2() = 0; // cl-note {{explicitly marked deprecated here}}
  int * [[deprecated]] operator*(); // cl-note {{explicitly marked deprecated here}}
  Q & [[deprecated]] operator=(int); // cl-note {{explicitly marked deprecated here}}
  operator int * [[deprecated]] (); // ignored
  friend int * [[deprecated]] fr(Q &); // cl-note {{explicitly marked deprecated here}}
  const S & [[no_unique_address]] f7 = S();
  int * [[msvc::no_unique_address]] f8;
  union { int a; int * [[deprecated]] f9; }; // cl-note {{explicitly marked deprecated here}}
};
void uq(Q &q) {
  (void)q.f1;  // cl-warning {{'f1' is deprecated}}
  q.f2(1);     // cl-warning {{'f2' is deprecated}}
  (void)q.f3;
  (void)q.f4;  // cl-warning {{'f4' is deprecated}}
  (void)q.f5;  // cl-warning {{'f5' is deprecated}}
  (void)Q::f6; // cl-warning {{'f6' is deprecated}}
  q.g1();      // cl-warning {{'g1' is deprecated}}
  q.g2();      // cl-warning {{'g2' is deprecated}}
  (void)*q;    // cl-warning {{'operator*' is deprecated}}
  q = 1;       // cl-warning {{'operator=' is deprecated}}
  int *p = q;
  (void)p;
  fr(q);       // cl-warning {{'fr' is deprecated}}
  (void)q.f9;  // cl-warning {{'f9' is deprecated}}
}

// Functions: every attribute has its effect.
int * [[nodiscard]] fnd();
int *fnd0(), * [[nodiscard]] fnd1(), *fnd2();
void * [[noreturn]] fnr();
int ufnr() { fnr(); }
void unD() {
  fnd();  // cl-warning {{ignoring return value of function declared with 'nodiscard' attribute}}
  fnd0();
  fnd1(); // cl-warning {{ignoring return value of function declared with 'nodiscard' attribute}}
  fnd2(); // cl-warning {{ignoring return value of function declared with 'nodiscard' attribute}}
}
int * [[deprecated]] f1(int); // cl-note {{explicitly marked deprecated here}}
int * [[deprecated]] __stdcall f2(int); // cl-note {{explicitly marked deprecated here}}
int (* [[deprecated]] f3(int))(int); // cl-note {{explicitly marked deprecated here}}
auto f4(int) -> int * [[deprecated]];
int uf() {
  return *f1(1) + // cl-warning {{'f1' is deprecated}}
         *f2(1) + // cl-warning {{'f2' is deprecated}}
         f3(1)(1) + // cl-warning {{'f3' is deprecated}}
         *f4(1);
}

// Parameters: none without a name.
int p1(int * [[deprecated]] p) { return *p; } // cl-warning {{'p' is deprecated}} cl-note {{explicitly marked deprecated here}}
int p2(int * [[deprecated]]);
int p3(int (* [[deprecated]])(int));
int p4(int * [[noreturn]]);
int p5(int * [[maybe_unused]] a, int *b) { return 1; } // cl-warning {{unused parameter 'b'}}
int (*p6)(int * [[deprecated]] q);
auto p7 = [](int * [[deprecated]] p) { return *p; }; // cl-warning {{'p' is deprecated}} cl-note {{explicitly marked deprecated here}}
int up() { return p2(&x) + p3(fn) + p4(&x) + p5(&x, &x) + p6(&x) + p7(&x); }

// Locals, for, catch; not in a condition.
int l1() {
  int * [[maybe_unused]] a = &x;
  int *b = &x; // cl-warning {{unused variable 'b'}}
  for (int * [[deprecated]] i = &x; i;) // cl-warning {{'i' is deprecated}} cl-note {{explicitly marked deprecated here}}
    break;
  int *arr[2];
  for (int * [[deprecated]] i : arr) // cl-note {{explicitly marked deprecated here}}
    (void)i; // cl-warning {{'i' is deprecated}}
  if (int * [[deprecated]] i = &x)
    (void)i;
  if (int * [[deprecated]] i = &x; true) // cl-note {{explicitly marked deprecated here}}
    (void)i; // cl-warning {{'i' is deprecated}}
  try {
  } catch (int * [[deprecated]] e) { // cl-note {{explicitly marked deprecated here}}
    (void)e; // cl-warning {{'e' is deprecated}}
  } catch (S & [[deprecated]]) {
  }
  auto & [[deprecated]] r = x; // cl-note {{explicitly marked deprecated here}}
  return r; // cl-warning {{'r' is deprecated}}
}

// typedef; not in an alias declaration.
typedef int * [[gsl::suppress("x")]] Ts;
typedef int *T0, * [[deprecated]] T1, *T2; // cl-note 2 {{explicitly marked deprecated here}}
T0 t0;
T1 t1; // cl-warning {{'T1' is deprecated}}
T2 t2; // cl-warning {{'T2' is deprecated}}
using T3 = int * [[deprecated]];
T3 t3;
template <class Z> using T4 = Z * [[deprecated]];
T4<int> t4;

// Templates.
template <class T> T * [[deprecated]] tf(T); // cl-note {{explicitly marked deprecated here}}
template <class T> T * [[deprecated]] tv = 0; // cl-note {{explicitly marked deprecated here}}
template <class T> struct TC { T * [[deprecated]] f; T * [[deprecated]] g(int); }; // cl-note 2 {{explicitly marked deprecated here}}
template <int * [[deprecated]] P> int nt() { return *P; }
template <class T> struct X {};
X<int * [[deprecated]]> xa;
template <class T = int * [[deprecated]]> struct Y {};
int ut(TC<int> &c) {
  (void)*tf(1);    // cl-warning {{'tf<int>' is deprecated}}
  (void)tv<int>;   // cl-warning {{'tv<int>' is deprecated}}
  (void)c.f;       // cl-warning {{'f' is deprecated}}
  (void)c.g(1);    // cl-warning {{'g' is deprecated}}
  return nt<&x>();
}
template <class T> T *ti(T) { return 0; }
template int * [[deprecated]] ti(int); // cl-note {{explicitly marked deprecated here}}
int *uti() { return ti(1); } // cl-warning {{'ti<int>' is deprecated}}

// Type-ids: ignored, whatever it is. new-type-ids.
int s1 = sizeof(int * [[noreturn]]) + alignof(int * [[fallthrough]]) + sizeof(int * alignas(64));
int *c1(void *p) { return (int * [[likely]])p; }
int *c2(void *p) { return static_cast<int * [[deprecated]]>(p); }
int **n1() { return new (int * [[nodiscard]]); }
int **n2() { return new int * [[deprecated]]; }
int **n3() { return new int * [[deprecated]] [3]; }
int **n4() { return new int * [[nodiscard]]; } // cl-error {{'nodiscard' attribute cannot be applied to types}}
int **n5() { return new int * [[msvc::noinline]]; } // cl-warning {{'msvc::noinline' attribute ignored}}

// What cl rejects, ignores or does not know.
int * [[noreturn]] e1; // cl-error {{'noreturn' attribute only applies to functions}}
int * [[fallthrough]] e2; // cl-error {{'fallthrough' attribute cannot be applied to a declaration}}
int * [[likely]] e3; // cl-error {{'likely' attribute cannot be applied to a declaration}}
int * [[no_unique_address]] e4; // cl-error {{attribute [[no_unique_address]] can only be applied to a non-static data member that is not a bit-field}}
int * [[nodiscard]] e5; // cl-warning {{'nodiscard' attribute only applies to}}
int * [[msvc::noinline]] e6;
int * [[msvc::flatten]] e7;
int * [[msvc::forceinline]] e8; // cl-error {{'msvc::forceinline' attribute cannot be applied to types}}
int * [[msvc::intrinsic]] e9; // cl-error {{'msvc::intrinsic' attribute cannot be applied to types}}
int * [[msvc::constexpr]] e10; // cl-error {{'msvc::constexpr' attribute only applies to}}
int * [[msvc::foo]] e11; // cl-warning {{unknown attribute 'msvc::foo' ignored}}
int * [[foo]] e12; // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{'foo': all unscoped attribute names are reserved for future standardization}}
int * [[gnu::unused]] e13; // cl-warning {{unknown attribute 'gnu::unused' ignored}}
int * [[clang::annotate_type("x")]] e14; // cl-warning {{unknown attribute 'clang::annotate_type' ignored}}
int * [[gsl::suppress("x")]] e15;
int * [[carries_dependency]] e16; // cl-warning {{'carries_dependency' attribute ignored}}
int * [[msvc::noinline]] e17();
int * [[msvc::forceinline]] e18();
int * [[msvc::lifetimebound]] e19();
int se = sizeof(int * [[foo]]); // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{'foo': all unscoped attribute names are reserved for future standardization}}
using ue = int * [[foo]];

void sb(S &s) {
  auto & [[foo]] [a] = s; // cl-error {{'foo' attribute cannot be applied to types}}
  auto & [[deprecated]] [b] = s; // cl-error {{'deprecated' attribute cannot be applied to types}}
}

// alignas is taken as the others.
int * alignas(64) al;
static_assert(__alignof(al) == 64, "");
#endif
