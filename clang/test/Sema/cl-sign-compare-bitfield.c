// CL-SIGN-COMPARE, CL-BITFIELD-BY-TYPE in C: cl 19.51 (observed) compares a
// bit-field as a plain field of its type: an unsigned one of 5 bits can collide
// with a negative int, too.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Xclang -verify -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 -Xclang -verify=rel -- %s

extern int vi; extern unsigned vu;
struct B { unsigned u : 5; unsigned short us : 5; int n : 4; }; extern struct B b;
int e1(void) { return b.u == vi; } // expected-warning {{comparison of integers of different signs}}
int e2(void) { return b.n == vu; } // expected-warning {{comparison of integers of different signs}}
int e3(void) { return b.u - 1 == vi; } // expected-warning {{comparison of integers of different signs}}
int r1(void) { return b.u < vi; } // expected-warning {{comparison of integers of different signs}} rel-warning {{comparison of integers of different signs}}
int s1(void) { return b.us == vu; }
int s2(void) { return b.u + 1 == vu; }
int s3(void) { return b.us == vi; }
