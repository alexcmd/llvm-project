// CL-EXPORT: 'export' outside a module interface is an error of its own in cl
// (C3378), also before C++20, and the declaration behind it is used.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -std=c++17 -fsyntax-only -verify %s

export int f(); // expected-error {{export declaration can only be used within a module interface}}
export int g() { return f(); } // expected-error {{export declaration can only be used within a module interface}}
export namespace N { // expected-error {{export declaration can only be used within a module interface}}
int h();
}
int use() { return f() + g() + N::h(); }
