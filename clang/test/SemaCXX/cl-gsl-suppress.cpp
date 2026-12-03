// CL-GSL-SUPPRESS: cl 19.44 (observed) takes any balanced tokens as the
// arguments of [[gsl::suppress]] and is silent; clang wants string literals.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -fsyntax-only -verify=std %s

[[gsl::suppress(x)]] int y1; // std-error {{expected string literal as argument of 'suppress' attribute}}
[[gsl::suppress(bounds.1)]] int y2; // std-error {{expected string literal}}
[[gsl::suppress(26400)]] int y3; // std-error {{expected string literal}}
[[gsl::suppress(es.47, type.4)]] void g1() {} // std-error {{expected string literal}}
[[gsl::suppress(con.4, justification: "x")]] void g2() {} // std-error {{expected string literal}}
[[gsl::suppress(f(a, (b)), a::b, a[1], const)]] void g3() {} // std-error {{expected string literal}}
[[gsl::suppress()]] int y4; // std-error {{'gsl::suppress' attribute takes at least 1 argument}}
[[gsl::suppress]] int y5; // std-error {{'gsl::suppress' attribute takes at least 1 argument}}
[[gsl::suppress("a", b.1)]] void g4() {} // std-error {{expected string literal}}
[[gsl::suppress("type.1", "bounds.2")]] void g5() {}
[[gsl::suppress("a" "b")]] void g6() {}
typedef int && [[gsl::suppress(x)]] r1; // std-error {{expected string literal}}
void st() { [[gsl::suppress(type.1)]] { int a = 0; (void)a; } } // std-error {{expected string literal}}
[[gsl::foo(x)]] int y6; // cl-warning {{unknown attribute 'gsl::foo' ignored}} std-warning {{unknown attribute 'gsl::foo' ignored}}
