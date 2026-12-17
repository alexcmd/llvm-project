// CL-C4717: cl 19.51 (observed) reports C4717 for a function it generates code
// for: silent on a static or inline function, a member or a function of an
// unnamed namespace that nothing emitted uses (the recursive call is no use).

// REQUIRES: x86-registered-target
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Od /Fo%t.obj -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Fo%t.obj -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /wd4717 /Fo%t.obj -Xclang -verify=none -- %s
// Without code generation only what is always emitted (cl /Zs: none).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs -Xclang -verify=zs -- %s
// Without the cl rules: all of them.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++14 -fsyntax-only -Winfinite-recursion -verify=std %s

// none-no-diagnostics

void e1() { e1(); } // cl-warning {{call itself}} zs-warning {{call itself}} std-warning {{call itself}}
static void s1() { s1(); } // std-warning {{call itself}}
static void s2() { s2(); } // cl-warning {{call itself}} std-warning {{call itself}}
void u2() { s2(); }
static int s3(int i) { return s3(i - 1); } // std-warning {{call itself}}
static int s4(int i) { return s4(i - 1); } // cl-warning {{call itself}} std-warning {{call itself}}
int (*p4)(int) = s4;
static void s5() { s5(); } // std-warning {{call itself}}
static void u5() { s5(); }
static void s6() { s6(); } // std-warning {{call itself}}
int n6 = sizeof(&s6);
inline void i1() { i1(); } // std-warning {{call itself}}
inline void i2() { i2(); } // cl-warning {{call itself}} std-warning {{call itself}}
void u7() { i2(); }
namespace { void n1() { n1(); } } // std-warning {{call itself}}
struct M { void m() { m(); } }; // std-warning {{call itself}}
struct N { void m() { m(); } }; // cl-warning {{call itself}} std-warning {{call itself}}
void u8(N &n) { n.m(); }
__declspec(dllexport) inline void d1() { d1(); } // cl-warning {{call itself}} zs-warning {{call itself}} std-warning {{call itself}}
__forceinline void f1() { f1(); } // std-warning {{call itself}}
#pragma warning(push)
#pragma warning(disable : 4717)
static void o1() { o1(); }
void u9() { o1(); }
#pragma warning(pop)
