// CL-C4700-RECORD in C: a member read, and (clang's own analysis) the whole
// record, once.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fsyntax-only -Wuninitialized -verify %s

struct S { int a; int b; };
void use(int);
void byval(struct S);
void f1(void) { struct S s; use(s.a); } // expected-warning {{variable 's' is uninitialized when used here}}
void f2(void) { struct S s; s.a = 1; use(s.b); } // expected-warning {{variable 's' is uninitialized when used here}}
void f3(void) { struct S s; byval(s); } // expected-warning {{variable 's' is uninitialized when used here}} expected-note {{initialize the variable 's' to silence this warning}}
void f4(void) { struct S s; s.b = 1; use(s.b); }
void f5(void) { struct S s = {0}; use(s.b); }
