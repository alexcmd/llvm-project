void f(const void *);
void g(const int *);
void r(const int &);
int t() {
  int x; f(&x);
  int y; g(&y);
  int a; r(a);
  int w; return w;
}

// CL-UNINIT-CONST: cl 19.44 (observed) reports only line 8 (C4700, level 1)
// at /W1 and /W4; no warning for the const pointer and reference arguments.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -fsyntax-only -- %s 2>&1 | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -Wuninitialized-const-pointer -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=NAMED %s
// CHECK-NOT: -Wuninitialized-const-
// CHECK: (8,{{[0-9]+}}): warning: variable 'w' is uninitialized when used here [-Wuninitialized]
// CHECK-NOT: -Wuninitialized-const-
// NAMED: (5,{{[0-9]+}}): warning: variable 'x' is uninitialized when passed as a const pointer argument here [-Wuninitialized-const-pointer]
