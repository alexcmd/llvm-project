// CL-ALIGNAS-SUBJECT in C: cl 19.51 (observed): C7704 for a typedef, C2024 for a
// function; a parameter, a bit-field (laid out as with __declspec(align)) and a
// 'register' variable are accepted.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c17 -fsyntax-only -Wno-microsoft-padded-alignas -verify %s

typedef _Alignas(16) int T; // expected-error {{'_Alignas' specifier can be used on variables and structure fields only}}
_Alignas(16) void f(void); // expected-error {{'alignas' attribute applies to variables, data members and tag types only}}
void g(_Alignas(16) int p) {
  register _Alignas(16) int r = p;
  (void)r;
}
struct A { int x; _Alignas(16) int b : 3; };
struct D { int x; __declspec(align(16)) int b : 3; };
_Static_assert(sizeof(struct A) == 32 && _Alignof(struct A) == 16, "");
_Static_assert(sizeof(struct A) == sizeof(struct D), "");
