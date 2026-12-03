// CL-ATTR-AFTER-CV: cl 19.44 (observed) accepts [[...]] after a cv-qualifier
// of a ptr-operator and ignores it, whatever it is, in lambda parameters and
// trailing return types, template parameters, requires-expression parameters
// and namespace-scope function templates (parameters and return type, also
// out-of-line members of class templates and explicit specializations).
// Elsewhere it is an error, as in clang.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -Wunused-parameter -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -fsyntax-only -verify=std %s

struct S;
void l() {
  auto l1 = [](int S::* * volatile [[maybe_unused]] x) {}; // cl-warning {{unused parameter 'x'}} cl-warning {{volatile-qualified parameter type}} std-warning {{volatile-qualified parameter type}} std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}}
  auto l2 = [](int * const [[deprecated]] x) { return *x; }; // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}} std-error {{undeclared identifier 'x'}}
  auto l3 = [](int * __restrict [[foo]] & x) { (void)x; }; // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}} std-error {{undeclared identifier 'x'}}
  (void)l1; (void)l2; (void)l3;
}
auto l4 = []() -> int * const [[deprecated]] * volatile [[foo]] { return nullptr; }; // cl-warning {{volatile-qualified return type}} std-error {{an attribute list cannot appear here}} std-error {{expected body of lambda expression}} std-error {{expected expression}}
template <int * volatile [[nodiscard]] x> struct T1 {}; // std-error {{an attribute list cannot appear here}} std-error {{expected ',' or '>' in template-parameter-list}}
template <class T> int ft(T * const [[deprecated]] x) { return *x; } // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}} std-error {{undeclared identifier 'x'}}
template <class T> T * const [[foo]] fr() { return nullptr; } // std-error {{an attribute list cannot appear here}}
template <class T> void fp(void (*g)(int * const [[deprecated]] x)); // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}}
template <class T> struct Q { void f(int *); };
template <class T> void Q<T>::f(int * const [[deprecated]] x) { (void)x; } // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}} std-error {{undeclared identifier 'x'}}
template <class T> concept C = requires(T * const [[foo]] x) { x; }; // std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}} std-error {{undeclared identifier 'x'}}

// Errors in cl too.
extern int * const [[deprecated]] e1; // cl-error {{an attribute list cannot appear here}} std-error {{an attribute list cannot appear here}}
void e2(int * const [[deprecated]] x); // cl-error {{an attribute list cannot appear here}} cl-error {{expected ')'}} cl-note {{to match}} std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}}
struct M { int * const [[deprecated]] m; }; // cl-error {{an attribute list cannot appear here}} std-error {{an attribute list cannot appear here}}
struct MT { template <class T> void f(T * const [[deprecated]] x); }; // cl-error {{an attribute list cannot appear here}} cl-error {{expected ')'}} cl-note {{to match}} std-error {{an attribute list cannot appear here}} std-error {{expected ')'}} std-note {{to match}}
template <class T> T * const [[deprecated]] v = nullptr; // cl-error {{an attribute list cannot appear here}} std-error {{an attribute list cannot appear here}}
using U = int * volatile [[deprecated]]; // cl-error {{an attribute list cannot appear here}} std-error {{an attribute list cannot appear here}}
auto f3() -> int * const [[deprecated]]; // cl-error {{an attribute list cannot appear here}} std-error {{an attribute list cannot appear here}}
