int f(int a, int b, int c) {
  int r = 0;
  if (a & b == c) r++;
  if (a | b < c) r++;
  if (a ^ b != c) r++;
  r += a << b + c;
  if (a && b || c) r++;
  r += a & b | c;
  return r;
}

// CL-PRECEDENCE: cl 19.44 (observed) reports C4554 on lines 3-6 from /W3 (not
// at /W1); a && b || c and a & b | c are not C4554.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=W1 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W3 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W3 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W3 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W3 /wd4554 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=W1 %s
// RUN: %clang --target=x86_64-pc-windows-msvc -Wparentheses -fsyntax-only %s 2>&1 | FileCheck --check-prefix=NOCL %s
// W1-NOT: warning
// W3: (3,{{[0-9]+}}): warning: & has lower precedence than ==; == will be evaluated first [-Wmicrosoft-precedence-bitwise-rel]
// W3: (4,{{[0-9]+}}): warning: | has lower precedence than <; < will be evaluated first [-Wmicrosoft-precedence-bitwise-rel]
// W3: (5,{{[0-9]+}}): warning: ^ has lower precedence than !=; != will be evaluated first [-Wmicrosoft-precedence-bitwise-rel]
// W3: (6,{{[0-9]+}}): warning: operator '<<' has lower precedence than '+'; '+' will be evaluated first [-Wshift-op-parentheses]
// W3-NOT: (7,
// W3-NOT: (8,
// NOCL: warning: & has lower precedence than ==; == will be evaluated first [-Wparentheses]
