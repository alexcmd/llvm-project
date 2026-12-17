// CL-C4701-LOOP: cl 19.51 (observed, /Od and /O2): a variable the body of a loop
// assigns is no C4701 after it when the first test of the loop is known to be
// true: one comparison of local integers (int or wider, not converted) and
// constants, where the last change of the variable was a constant. Everything
// else is reported: &&, i < n - 1, a char, short or bool counter, pointers.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /EHsc -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /EHsc -Wno-unused-but-set-variable -Xclang -verify=c4701 -- %s
// Without the cl rules: clang's own answer.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -DSTD -Wconditional-uninitialized -verify=std %s

// none-no-diagnostics

extern int v, w; extern unsigned vu; void use(int); int get(void *); bool fb();
#ifdef STD
void std1() { int s; for (int i = 0; i < 4; i++) s = i; use(s); } // std-warning {{variable 's' may be uninitialized when used here}} std-note {{initialize the variable 's' to silence this warning}}
#else
void a1() { int s; int n = 4; for (int i = 0; i < n; i++) s = i; use(s); }
void a2() { int s; for (int i = 0; i < 4; i++) s = i; use(s); }
void a3() { int s; for (int i = 0; i < v; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a4() { int s; int i = 0; while (i < 3) { s = i; i++; } use(s); }
void a5() { int s; int i; i = 0; while (i < 3) { s = i; i++; } use(s); }
void a8() { int s; int i = 0; i += v; for (; i < 3; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a9() { int s; unsigned i; for (i = 0; i < 3; ++i) s = i; use(s); }
void a10() { int s; for (short i = 0; i < 3; ++i) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a11() { int s; for (char c = 'a'; c != 'c'; ++c) s = c; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a12() { int s; bool d = false; while (!d) { s = 1; d = fb(); } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a13() { int s; bool d = true; while (d) { s = 1; d = fb(); } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a14() { int s; for (int i = 0; i < 3LL; ++i) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a15() { int s; int n = 4; for (int i = 0; i < n - 1; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a16() { int s; int q[3]; for (int *p = q; p != q + 3; ++p) s = *p = 1; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a17() { int s; for (int i = 0; i < 3 && v; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a18() { int s; for (int i = 0; i < 3; i++) { if (v) s = i; } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a19() { int s; for (int i = 0; i < 3; i++) { if (i == 1) continue; s = i; } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a20() { int s; for (int i = 0; i < 3; i++) { if (v) break; s = i; } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a21() { int s; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) s = j; use(s); }
void a22() { int s; for (int i = 0; i < v; i++) for (int j = 0; j < 3; j++) s = j; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a23() { int s; while (v) s = v; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a24() { int s; while (true) { if (v) { s = 1; break; } } use(s); }
void a25() { int s; do { s = 1; } while (v); use(s); }
void a27() { int s; int q[3] = {}; for (int x : q) s = x; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a28() { int s; int i = 0; get(&i); for (; i < 3; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a29() { int s; int i = 0; ++i; for (; i < 3; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a30() { int s; const int n = v; for (int i = 0; i < n; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a31(int n) { int s; for (int i = 0; i < n; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a32() { int s; for (int i = 3; i; ) { s = --i; } use(s); }
void a33() { int s; int n = 4; n = v; for (int i = 0; i < n; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a34() { int s; for (float f = 0; f < 3; f++) s = 1; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a36() { int s; int n = 0; for (int i = 0; i < n; i++) s = i; use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a37() { int s; int i = 0; for (;; i++) { if (i >= 3) break; s = i; } use(s); } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a39() { int s; for (int i = 0; i < v; i++) { if (i > 0) use(s); s = i; } } // c4701-warning {{variable 's' may be uninitialized when used here}} c4701-note {{initialize the variable 's' to silence this warning}}
void a42() { int *s; for (long long i = 0; i < 3; i++) s = (int *)i; use(*s); }
void a43() { double s; int n = 2; while (n) { s = n; --n; } use((int)s); }
void a44() { int s; enum { N = 3 }; for (int i = 0; !(i >= N); i++) s = i; use(s); }
void a46() { int s; for (int i = 0; i < 3; i++) { if (v) return; s = i; } use(s); }
void a47() { int s; for (int i = 0, n = 3; i < n; i++) s = i; s += 1; }
void a48() { int s; for (int k = 0; k < v; k++) { for (int i = 0; i < 3; i++) s = i; use(s); } }
void a50() { int s, t; int n = 4; for (int i = 0; i < n; i++) { s = i; t = v; } if (v) use(s); use(t); }
#endif
