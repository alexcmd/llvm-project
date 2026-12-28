// CL-PRAGMA-DEPRECATED: cl 19.44 (observed) #pragma deprecated(name, ...):
// every later token spelled as a listed name is C4995 (level 3), also in a
// macro expansion (once per use), #if, #ifdef and #ifndef; not in #define,
// #undef, defined(), a string, an unused or stringized macro argument, or a
// later #pragma deprecated. The list is macro-expanded. Without the cl rules
// the pragma is unknown.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fsyntax-only -Wunknown-pragmas -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -Wunknown-pragmas -verify=std %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W1 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W3 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W3 %s
// W1-NOT: name was marked
// W3: warning: 'f1': name was marked as #pragma deprecated [-Wmicrosoft-pragma-deprecated]

void f1();
void f2();
struct S { int f1; };
struct C1 { int m; };
#define MAC 1
#pragma deprecated(f1, C1) // std-warning {{unknown pragma ignored}}
#pragma deprecated(MAC) // std-warning {{unknown pragma ignored}} cl-warning {{#pragma deprecated expected ')'}}
#pragma deprecated(f2) // std-warning {{unknown pragma ignored}}
#pragma deprecated(f2) // std-warning {{unknown pragma ignored}}
#pragma deprecated yy // std-warning {{unknown pragma ignored}} cl-warning {{#pragma deprecated expected '('}}
#define CALL f1()
#ifdef f1 // cl-warning {{'f1': name was marked as #pragma deprecated}}
#endif
#if defined(f1)
#endif
const char *s = "f1";
int g(S &x) {
  CALL; // cl-warning {{'f1': name was marked as #pragma deprecated}}
  x.f1 = 2; // cl-warning {{'f1': name was marked as #pragma deprecated}}
  f1(); // cl-warning {{'f1': name was marked as #pragma deprecated}}
  C1 c; (void)c; // cl-warning {{'C1': name was marked as #pragma deprecated}}
  int y = MAC;
  return y;
}
void f2() {} // cl-warning {{'f2': name was marked as #pragma deprecated}}

#define ID(x) x
#define TWICE(x) x + x
#define STR(x) #x
#define DROP(x) 0
int v1;
#pragma deprecated(v1) // std-warning {{unknown pragma ignored}}
#if v1 // cl-warning {{'v1': name was marked as #pragma deprecated}}
#endif
int a = ID(v1); // cl-warning {{'v1': name was marked as #pragma deprecated}}
int b = TWICE(v1); // cl-warning {{'v1': name was marked as #pragma deprecated}}
const char *c = STR(v1);
int d = DROP(v1);
#ifndef v1 // cl-warning {{'v1': name was marked as #pragma deprecated}}
#endif
#undef v1
int zz;
#define MZ zz
#pragma deprecated(MZ) // std-warning {{unknown pragma ignored}}
int e = zz; // cl-warning {{'zz': name was marked as #pragma deprecated}}
#define v1 zz
int q = v1; // cl-warning {{'v1': name was marked as #pragma deprecated}} cl-warning {{'zz': name was marked as #pragma deprecated}}
