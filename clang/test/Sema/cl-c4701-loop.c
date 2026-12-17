// CL-C4701-LOOP in C (cl 19.51, observed): see SemaCXX/cl-c4701-loop.cpp.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Xclang -verify -- %s

extern int v; void use(int);
void a1(void) { int s; int n = 4; for (int i = 0; i < n; i++) s = i; use(s); }
void a2(void) { int s, i; for (i = 0; i < 4; i++) s = i; use(s); }
void a3(void) { int s, i; for (i = 0; i < v; i++) s = i; use(s); } // expected-warning {{variable 's' may be uninitialized when used here}} expected-note {{initialize the variable 's' to silence this warning}}
void a4(void) { int s; const int n = 4; int i; for (i = 0; i < n; i++) s = i; use(s); }
void a5(void) { int s; int i = 3; while (i) { s = i; i--; } use(s); }
