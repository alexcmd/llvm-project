// CL-C4463: cl 19.51 (observed) reports a constant a bit-field cannot hold in
// C++ only.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /TC -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /TP -Xclang -verify=cl -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c17 -fsyntax-only -verify=cl %s

// none-no-diagnostics

struct B { unsigned u5 : 5; int n4 : 4; unsigned char uc3 : 3; long long l9 : 9; int s1 : 1; };
extern struct B g;
void a1(void) { g.u5 = 40; } // cl-warning {{changes value from 40 to 8}}
void a2(void) { g.n4 = 15; } // cl-warning {{changes value from 15 to -1}}
void a3(void) { g.uc3 = 9; } // cl-warning {{changes value from 9 to 1}}
void a4(void) { g.l9 = 1000; } // cl-warning {{changes value from 1000 to -24}}
void a5(void) { g.n4 = -9; } // cl-warning {{changes value from -9 to 7}}
void a6(void) { g.s1 = 1; } // cl-warning {{changes value from 1 to -1}}
#ifndef __cplusplus
void a7(void) { struct B x = { 40, 40 }; g = x; } // cl-warning {{changes value from 40 to 8}} cl-warning {{changes value from 40 to -8}}
#endif
void a8(void) { g.u5 = 31; g.n4 = 7; }
