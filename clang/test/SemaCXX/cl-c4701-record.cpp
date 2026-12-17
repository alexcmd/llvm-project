// CL-C4701-RECORD: cl 19.51 (observed): C4701 (level 4), as for a scalar, when a
// member of a local record, or the whole record by value, is read and an
// overlapping part was assigned on some paths only. By the paths alone: a use
// that may assign the record (address, reference, method call) does, a loop
// counts as entered when its first test is of integer variables and constants
// with a known result. C4700 goes before C4701 for a variable.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /EHsc /std:c++17 -Xclang -verify=c4700 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /EHsc /std:c++17 -Xclang -verify=c4700,c4701 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /EHsc /std:c++17 /wd4701 -Xclang -verify=c4700 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /EHsc /std:c++17 /wd4700 -Xclang -verify=c4701 -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fcxx-exceptions -fexceptions -fsyntax-only -Wuninitialized -Wconditional-uninitialized -verify=none %s

// none-no-diagnostics

extern int vi;
struct S { int a; int b; void m(); };
struct BF { int x : 3; int y : 4; };
union U { int i; float f; };
void use(int); void byval(S); int get(void *); void add(int, int);
void fail() { throw 1; }

void m1() { S s; if (vi) s.a = 1; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m2() { S s; if (vi) s.a = 1; byval(s); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m3() { S s; if (vi) s.a = 1; s.a += 2; } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m4() { S s; if (vi) s.a = 1; s.b = 2; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m5() { S s; if (vi) s.a = 1; if (vi) use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m6() { S s; for (int i = 0; i < vi; i++) s.a = i; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m7() { S s; for (int i = 0; i < vi; i++) { if (i) use(s.a); s.a = i; } } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m8() { S s; for (int i = 0; i < 3; i++) { if (i == 1) continue; s.a = 1; } use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m9() { S s; for (int i = 0; i < 3; i++) { if (vi) s.a = 1; } use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m10() { S s; int i = 0; i += vi; for (; i < 3; i++) s.a = i; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m11() { S s; for (short i = 0; i < 3; ++i) s.a = i; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m12() { S s; switch (vi) { case 0: s.a = 1; break; case 1: s.a = 2; } use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m13() { S s; if (vi) get(&s); use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m14() { S s; do { if (vi) break; get(&s); } while (vi); use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m15() { S s; if (vi && get(&s)) vi = 1; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m16() { S s; for (int i = 0; i < vi; i++) { if (get(&s)) break; } use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m20() { U s; if (vi) s.f = 1; use(s.i); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void m21() { S s; use(s.a); get(&s); } // c4700-warning {{variable 's' is uninitialized when used here}}
void m22() { S s; if (vi) s.a = 1; use(s.a); use(s.b); } // c4700-warning {{variable 's' is uninitialized when used here}}

void o1() { S s; if (vi) s.a = 1; else s.a = 2; use(s.a); }
void o2() { S s; if (vi) s.a = 1; else s.b = 2; byval(s); }
void o3() { S s; if (vi) s.a = 1; else return; use(s.a); }
void o4() { S s; if (vi) s.a = 1; else fail(); use(s.a); }
void o5() { S s; if (vi) s.a = 1; s.b = 2; byval(s); }
void o6() { S s; if (vi) s.a = 1; (void)s.a; use(sizeof(s.a)); }
void o7() { S s; if (vi) s.a = 1; s.a |= 2; use(s.a); }
void o8() { S s; for (int i = 0; i < 3; i++) s.a = i; use(s.a); }
void o9() { S s; int i; for (i = 0; 3 > i; ++i) s.a = i; use(s.a); }
void o10() { S s; int i = 5; i = 0; while (i < 3) { s.a = i; i++; } use(s.a); }
void o11() { S s; const int n = 3; for (unsigned i = 0; i < n; ++i) s.a = 1; use(s.a); }
void o12() { S s; int n = 3; while (n) s.a = --n; use(s.a); }
void o13() { S s; while (true) { if (vi) { s.a = 1; break; } } use(s.a); }
void o14() { S s; while (!get(&s)) { } use(s.a); }
void o15() { S s; if (vi || get(&s)) return; use(s.a); }
void o16() { S s; if (get(&s) || vi) use(s.a); }
void o17() { S s; add(s.a, get(&s)); }
void o18() { S s; for (int i = 0; i < 3; i++) { if (get(&s)) break; } use(s.a); }
void o19() { S s; if (vi) { get(&s); goto out; } s.a = 1; out: use(s.a); }
void o30() { BF s; if (vi) s.x = 1; use(s.x); }
void o31() { S s; try { s.a = 1; use(1); } catch (...) { } use(s.a); }

template <class T> void t1(T) { S s; if (vi) s.a = 1; use(s.a); }
template <class T> void t2(T) { S s; if (vi) s.a = 1; use(s.a); } // c4701-warning {{variable 's' may be uninitialized when used here}}
void inst() { t2(1); t2('c'); } // c4701-note {{in instantiation of function template specialization 't2<int>' requested here}}
