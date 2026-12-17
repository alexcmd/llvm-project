// CL-ALIGNAS-AFTER-SPECIFIER: cl 19.44 (observed) accepts alignas and
// [[...]] between decl-specifiers and after the type, and applies them to the
// declared entity; on a parameter such an alignas is ignored silently.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -DCL -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s

typedef char Ch;
static alignas(4) char x; // std-error {{an attribute list cannot appear here}}
static alignas(8) Ch xt; // std-error {{'alignas' attribute cannot be applied to types}}
const alignas(8) char cc = 0; // std-error {{an attribute list cannot appear here}}
extern alignas(8) int ye; // std-error {{an attribute list cannot appear here}}
thread_local alignas(16) int t; // std-error {{an attribute list cannot appear here}}
static thread_local alignas(16) int t2; // std-error {{an attribute list cannot appear here}}
inline alignas(4) int iv = 0; // std-error {{an attribute list cannot appear here}}
static alignas(4) char a1, a2; // std-error {{an attribute list cannot appear here}}
char alignas(4) y; // std-error {{'alignas' attribute cannot be applied to types}}
struct S2 { char c; mutable alignas(4) char mm; }; // std-error {{an attribute list cannot appear here}} cl-warning {{'S2': structure was padded due to alignment specifier}}
struct S3 { char c; static alignas(8) char m; }; // std-error {{an attribute list cannot appear here}}
void f() { static alignas(16) int ls; (void)ls; } // std-error {{an attribute list cannot appear here}}
static [[deprecated]] int d; // std-error {{an attribute list cannot appear here}} cl-note {{'d' has been explicitly marked deprecated here}}
int use() { return d; } // cl-warning {{'d' is deprecated}}
void p1(const alignas(8) int p); // std-error {{an attribute list cannot appear here}}
void p2(int alignas(8) q) { (void)q; } // std-error {{'alignas' attribute cannot be applied to types}}
void p3(int * alignas(2) r); // cl-error {{'alignas' attribute applies to variables, data members and tag types only}} std-error {{'alignas' attribute cannot be applied to types}}

#ifdef CL
static_assert(__alignof(x) == 4, "x");
static_assert(__alignof(xt) == 8, "xt");
static_assert(__alignof(cc) == 8, "cc");
static_assert(__alignof(ye) == 8, "ye");
static_assert(__alignof(t2) == 16, "t2");
static_assert(__alignof(a2) == 4, "a2");
static_assert(__alignof(y) == 4, "y");
static_assert(sizeof(S2) == 8, "S2");
void g() { static alignas(16) int ls2; static_assert(__alignof(ls2) == 16, "ls2"); }
#endif
