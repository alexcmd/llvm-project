int a(void) { return undeclared_fn(3); }
static x1 = 3;
f2(void) { return 1; }
struct S1 { int q; }; struct S2 { int r; };
void p(void) {
  int i = 0; int *ip = &i; char *cp; struct S1 *s1 = 0; struct S2 *s2;
  cp = ip;
  s2 = s1;
  ip = i;
  i = ip;
  ip = 5;
}
int q(int *a2) { return *a2; }
int r(void) { char c = 0; return q(&c); }

// CL-C-WARNINGS: cl 19.44 compiles the C code above with warnings (observed,
// lines as above): C4133 (lines 7, 8, 14) and C4047 (9, 10, 11) from /W1,
// C4013 (1) from /W3, C4431 (2, 3) at /W4. clang-cl makes them warnings at the
// same levels instead of its default errors; /WX keeps the errors.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefixes=ALL,W1 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W3 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefixes=ALL,W3 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W4 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefixes=ALL,W4 %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /W4 /WX -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=WX %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W3 -### -c -- %s 2>&1 | FileCheck --check-prefix=ARGS %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W3 -### -c -TP -- %s 2>&1 | FileCheck --check-prefix=CXX %s

// W1-NOT: [-Wimplicit-function-declaration]
// W1-NOT: [-Wimplicit-int]
// W3: (1,{{[0-9]+}}): warning: call to undeclared function 'undeclared_fn'{{.*}} [-Wimplicit-function-declaration]
// W3-NOT: [-Wimplicit-int]
// W4: (1,{{[0-9]+}}): warning: call to undeclared function 'undeclared_fn'{{.*}} [-Wimplicit-function-declaration]
// W4: (2,{{[0-9]+}}): warning: type specifier missing, defaults to 'int'{{.*}} [-Wimplicit-int]
// W4: (3,{{[0-9]+}}): warning: type specifier missing, defaults to 'int'{{.*}} [-Wimplicit-int]
// ALL: (7,{{[0-9]+}}): warning: incompatible pointer types {{.*}} [-Wincompatible-pointer-types]
// ALL: (8,{{[0-9]+}}): warning: incompatible pointer types {{.*}} [-Wincompatible-pointer-types]
// ALL: (9,{{[0-9]+}}): warning: incompatible integer to pointer conversion {{.*}} [-Wint-conversion]
// ALL: (10,{{[0-9]+}}): warning: incompatible pointer to integer conversion {{.*}} [-Wint-conversion]
// ALL: (11,{{[0-9]+}}): warning: incompatible integer to pointer conversion {{.*}} [-Wint-conversion]
// ALL: (14,{{[0-9]+}}): warning: incompatible pointer types {{.*}} [-Wincompatible-pointer-types]
// ALL-NOT: error

// WX: (7,{{[0-9]+}}): error: incompatible pointer types
// WX: (9,{{[0-9]+}}): error: incompatible integer to pointer conversion

// ARGS: "-Wno-error=implicit-function-declaration" "-Wno-error=implicit-int" "-Wno-error=incompatible-pointer-types" "-Wno-error=int-conversion"
// CXX-NOT: "-Wno-error=implicit-function-declaration"
