// F75: cl 19.44 cases of C4715, C4701, C4702, C4390, C4099, C4191 and C4996
// that clang-cl missed (observed; every expected line below is a line cl
// reports for this file with the same flags).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /EHsc -DFLOW -Xclang -verify=flow -Xclang -verify-ignore-unexpected=note -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W3 -DEMPTY -Xclang -verify=empty -Xclang -verify-ignore-unexpected=note -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 -DTAGS -Xclang -verify=tags -Xclang -verify-ignore-unexpected=note -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /w44191 -DCASTS -Xclang -verify=casts -Xclang -verify-ignore-unexpected=note -- %s
// RUN: %clang_cl --target=i686-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /w44191 -DCASTS -DX86 -Xclang -verify=casts,casts86 -Xclang -verify-ignore-unexpected=note -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W3 -DDEPR -Xclang -verify=depr -Xclang -verify-ignore-unexpected=note -- %s
// Without the cl rules the clang behaviour stays.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fno-ms-cl-rules -std=c++17 -fsyntax-only -Wall -DDEPR -verify=std -verify-ignore-unexpected=note %s

#if defined(FLOW)
enum E { A, B };
enum class F { X, Y };
// C4715: a switch covering every enumerator can still fall through.
int r1(E e) { switch (e) { case A: return 1; case B: return 2; } } // flow-warning {{non-void function does not return a value in all control paths}}
int r2(F e) { switch (e) { case F::X: return 1; case F::Y: return 2; } } // flow-warning {{non-void function does not return a value in all control paths}}
// C4701: set in every case of such a switch, or only in a loop body.
int u1(E e) { int x; switch (e) { case A: x = 1; break; case B: x = 2; break; } return x; } // flow-warning-re {{variable 'x' {{is used uninitialized whenever|may be uninitialized when used here}}}}
int u2(int n) { int x; for (int i = 0; i < n; ++i) x = i; return x; } // flow-warning {{variable 'x' may be uninitialized when used here}}
int u3(int n) { int x; while (n--) x = n; return x; } // flow-warning {{variable 'x' may be uninitialized when used here}}
// C4702: unreachable statements and returns; not after a covered switch.
void g();
[[noreturn]] void nr();
int c1() { return 1; g(); } // flow-warning {{code will never be executed}}
int c2() { throw 1; g(); return 0; } // flow-warning {{code will never be executed}}
int c3() { for (;;) { g(); } return 0; } // flow-warning {{'return' will never be executed}}
int c4(int x) { return x; return 0; } // flow-warning {{'return' will never be executed}}
int c5(int x) { if (x) return 1; else return 2; g(); return 3; } // flow-warning {{code will never be executed}}
int c6() { return 1; int y = 2; return y; } // flow-warning {{code will never be executed}}
int c7(E e) { switch (e) { case A: return 1; case B: return 2; } return 0; }
int c8() { nr(); return 0; } // flow-warning {{'return' will never be executed}}
#endif

#if defined(EMPTY)
// C4390: also with the ';' on the next line or after an empty macro.
#define NOTHING
void g();
void e1(int a) {
  if (a); // empty-warning {{if statement has empty body}}
  if (a); else g();
  if (a)
    ; // empty-warning {{if statement has empty body}}
  if (a) NOTHING; // empty-warning {{if statement has empty body}}
  if (a) {}
  if (a) ; g(); // empty-warning {{if statement has empty body}}
}
#endif

#if defined(TAGS)
// C4099: an explicit specialization against its own earlier declaration,
// not against the primary template.
template <class T> struct X;
template <class T> class X { }; // tags-warning {{'X' defined as a class template here but previously declared as a struct template}}
template <> class X<int>;
template <> struct X<int> {}; // tags-warning {{'X' defined as a struct here but previously declared as a class}}
template <class T> struct T1;
template <> class T1<int> {};
class C; struct C; // tags-warning {{struct 'C' was previously declared as a class}}
#endif

#if defined(CASTS)
// C4191 (off by default): return or common parameter types that differ
// (integers of one size and pointers match), fewer parameters, another
// calling convention; no exception for void (*)(void).
typedef int (*FI)(int);
typedef void (*FV)(void);
int f(int);
void v(int);
void v0();
struct S { int x; };
S fs(int);
int *fp(int);
void use() {
  FV a = (FV)f; // casts-warning {{converts to incompatible function type}}
  FI b = (FI)v0; // casts-warning {{converts to incompatible function type}}
  auto c = (void (*)(int))f; // casts-warning {{converts to incompatible function type}}
  auto d = (int (*)(int, int))f;
  FI e = reinterpret_cast<FI>(&v0); // casts-warning {{converts to incompatible function type}}
  auto a1 = (int (*)())f; // casts-warning {{converts to incompatible function type}}
  auto a2 = (int (*)(long))f;
  auto a3 = (int (*)(int, ...))f;
  auto a4 = (void (*)(int, int))v;
  auto a5 = (unsigned (*)(int))f;
  auto a7 = (void (*)(int))v0;
  auto a8 = (int (*)(double))f; // casts-warning {{converts to incompatible function type}}
  auto a9 = (int (*)(int *))f; // casts-warning {{converts to incompatible function type}}
  auto a10 = (char (*)(int))f; // casts-warning {{converts to incompatible function type}}
  auto a12 = (S (*)(int))f; // casts-warning {{converts to incompatible function type}}
  auto a13 = (int (*)(int))fs; // casts-warning {{converts to incompatible function type}}
  auto a14 = (void *(*)(int))fp;
  auto a15 = (int(__stdcall *)(int))f; // casts86-warning {{converts to incompatible function type}}
  auto a17 = (void (*)())v; // casts-warning {{converts to incompatible function type}}
  auto a18 = (void (*)(...))v; // casts-warning {{converts to incompatible function type}}
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)a1; (void)a2; (void)a3;
  (void)a4; (void)a5; (void)a7; (void)a8; (void)a9; (void)a10; (void)a12;
  (void)a13; (void)a14; (void)a15; (void)a17; (void)a18;
}
#endif

#if defined(DEPR)
// C4996: also inside a deprecated function or class member; a deprecated
// class naming itself in its members is silent.
[[deprecated]] void d1();
__declspec(deprecated) void d2();
[[deprecated]] void u1() { d1(); } // depr-warning {{'d1' is deprecated}}
__declspec(deprecated) void u2() { d2(); } // depr-warning {{'d2' is deprecated}}
struct [[deprecated]] DS { void m() { d1(); } }; // depr-warning {{'d1' is deprecated}}
[[deprecated]] int dv;
[[deprecated]] void u3() { dv = 1; } // depr-warning {{'dv' is deprecated}}
void ok() { d1(); } // depr-warning {{'d1' is deprecated}} std-warning {{'d1' is deprecated}}
struct [[deprecated]] T {};
[[deprecated]] void u4(T); // depr-warning {{'T' is deprecated}}
void u5(T); // depr-warning {{'T' is deprecated}} std-warning {{'T' is deprecated}}
struct [[deprecated]] Self {
  Self() {}
  Self(const Self &) {}
  static Self make() { return Self(); }
};
#endif
