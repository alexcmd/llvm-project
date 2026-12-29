void f(const char *cp, const int *ip) {
  char *p = cp;
  int *q;
  q = ip;
  (void)p; (void)q;
}
void g(char *);
void h(const char *s) { g(s); }
void g2(char **);
void k(const char **pp) { char **p2 = pp; p2 = pp; g2(pp); (void)p2; }
char **r(const char **pp) { return pp; }

// CL-C-WARNINGS: cl 19.44 (observed) reports C4090 on lines 2, 4 and 8 from
// /W1 and is silent on the nested const char ** to char ** (lines 10, 11),
// also at /W4.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -fsyntax-only -- %s 2>&1 | FileCheck %s
// RUN: %clang --target=x86_64-pc-windows-msvc -fsyntax-only %s 2>&1 | FileCheck --check-prefix=NOCL %s
// CHECK: (2,{{[0-9]+}}): warning: initializing 'char *' with an expression of type 'const char *' discards qualifiers
// CHECK: (4,{{[0-9]+}}): warning: assigning to 'int *' from 'const int *' discards qualifiers
// CHECK: (8,{{[0-9]+}}): warning: passing 'const char *' to parameter of type 'char *' discards qualifiers
// CHECK-NOT: nested pointer types
// NOCL: warning: initializing 'char **' with an expression of type 'const char **' discards qualifiers in nested pointer types
