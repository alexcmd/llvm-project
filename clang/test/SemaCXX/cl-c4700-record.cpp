// CL-C4700-RECORD: cl 19.51 (observed): C4700 (level 1) also when a member of a
// local record, or the whole record by value, is read and nothing that overlaps
// it was assigned on any path to the read. A use that may assign it (address,
// reference, method call, capture) silences it from there on; assigned on some
// paths is C4701 (cl-c4701-record.cpp).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W1 /EHsc /std:c++17 -Xclang -verify=c4700 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W1 /EHsc /std:c++17 /wd4700 -Xclang -verify=none -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fcxx-exceptions -fexceptions -fsyntax-only -Wuninitialized -verify=none %s

// none-no-diagnostics

extern int vi;
void use(int); void ref(int &); void ptr(void *);
struct S { int a; int b; void m(); };
struct N { S s; int c; };
struct D : S { int d; };
struct BF { int x : 3; int y : 4; };
union U { int i; float f; };
struct C { int a; C(); };
struct I { int a = 1; int b; };
struct P { S *p; int q[2]; };
void byval(S);

void m1() { S s; use(s.a); } // c4700-warning {{variable 's' is uninitialized when used here}}
void m2() { S s; s.b = 1; use(s.a); } // c4700-warning {{variable 's' is uninitialized when used here}}
void m3() { N n; n.s.a = 1; use(n.s.b); } // c4700-warning {{variable 'n' is uninitialized when used here}}
void m4() { D d; use(d.b); } // c4700-warning {{variable 'd' is uninitialized when used here}}
void m5() { BF b; use(b.x); } // c4700-warning {{variable 'b' is uninitialized when used here}}
void m6() { U u; use(u.i); } // c4700-warning {{variable 'u' is uninitialized when used here}}
void m7() { S s; s.a += 1; } // c4700-warning {{variable 's' is uninitialized when used here}}
void m8() { S s; s.a++; } // c4700-warning {{variable 's' is uninitialized when used here}}
void m9() { P p; use(p.p->a); } // c4700-warning {{variable 'p' is uninitialized when used here}}
void m10() { S s; if (vi) return; use(s.a); } // c4700-warning {{variable 's' is uninitialized when used here}}
void m11() { S s; if (vi) use(s.a); else s.a = 2; } // c4700-warning {{variable 's' is uninitialized when used here}}
void m12() { for (int i = 0; i < vi; i++) { S s; use(s.a); s.a = i; } } // c4700-warning {{variable 's' is uninitialized when used here}}
void m13() { S s; use(s.a); use(s.b); } // c4700-warning {{variable 's' is uninitialized when used here}}
S w1() { S s; return s; } // c4700-warning {{variable 's' is uninitialized when used here}}
void w2() { S s; byval(s); } // c4700-warning {{variable 's' is uninitialized when used here}}
void w3() { S s; S t = s; use(t.a); } // c4700-warning {{variable 's' is uninitialized when used here}}
void w4() { S s, t; t = s; use(t.a); } // c4700-warning {{variable 's' is uninitialized when used here}}

void o1() { S s; s.a = 1; use(s.a); }
void o2() { S s; s.a = 1; byval(s); }
void o3() { S s; if (vi) s.a = 1; use(s.a); }
void o4() { S s; for (int i = 0; i < vi; i++) { if (i) use(s.a); s.a = i; } }
void o5() { S s; ptr(&s); use(s.a); }
void o6() { S s; ref(s.b); use(s.b); }
void o7() { S s; s.m(); use(s.a); }
void o8() { S s; auto l = [&] { s.a = 1; }; l(); use(s.a); }
void o9() { S s = {}; use(s.a); }
void o10() { S s{}; use(s.a); }
void o11() { C c; use(c.a); }
void o12() { I i; use(i.b); }
void o13() { BF b; b.y = 1; use(b.x); }
void o14() { U u; u.f = 1; use(u.i); }
void o15() { S s; (void)s; (void)s.a; use(sizeof(s.a)); }
void o16() { P p; use(p.q[0]); }
void o17() { S s; s.a |= 1; use(s.a); }
void o18() { S s; if (0) use(s.a); }
void o19() { S s; try { s.a = 1; use(1); } catch (...) { use(s.a); } }
void o20() { N n; S t = {}; n.s = t; use(n.s.a); }
static inline void unused() { S s; use(s.a); }

template <class T> void t1(T) { S s; use(s.a); }
template <class T> void t2(T) { S s; use(s.a); } // c4700-warning {{variable 's' is uninitialized when used here}}
void inst() { t2(1); t2('c'); } // c4700-note {{in instantiation of function template specialization 't2<int>' requested here}}
