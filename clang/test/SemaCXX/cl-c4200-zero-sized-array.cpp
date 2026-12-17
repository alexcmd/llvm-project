// CL-C4200: cl 19.51 (observed): level 2, C++ only, for a member T d[] or
// T d[0] of a struct or union, local and nested ones too, in a class template
// when it is instantiated, once; not for a static member, a pointer or a
// reference to such an array.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W1 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 -Xclang -verify=c4200 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /wd4200 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /TC -DC -Xclang -verify=none -- %s

// none-no-diagnostics

struct S1 { int n; char d[]; }; // c4200-warning {{nonstandard extension used: zero-sized array in struct/union}} c4200-note {{this member will be ignored by a defaulted constructor or copy/move assignment operator}}
struct S2 { int n; char d[0]; }; // c4200-warning {{zero-sized array in struct/union}} c4200-note {{this member}}
#ifndef C
enum { Z };
union U { int n; char d[Z]; }; // c4200-warning {{zero-sized array in struct/union}} c4200-note {{this member}}
struct N { int n; struct { int m; char d[]; }; }; // c4200-warning {{zero-sized array in struct/union}} c4200-note {{this member}}
void f() {
  struct L { int n; int d[]; }; // c4200-warning {{zero-sized array in struct/union}} c4200-note {{this member}}
}
struct O { static int d[]; int (*p)[]; int (&r)[]; int e[1]; };
template <class T> struct H1 { int n; T d[]; };
template <class T> struct H2 { int n; T d[]; }; // c4200-warning {{zero-sized array in struct/union}} c4200-note {{this member}}
H2<int> *p1;
int s = sizeof(H2<int>) + sizeof(H2<char>); // c4200-note {{in instantiation of}}
#endif
