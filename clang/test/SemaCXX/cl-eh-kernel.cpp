// cl 19.44 (observed): /kernel rejects each try and throw with C2980.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fms-kernel -fsyntax-only -verify %s

void h();
void t() { throw 1; } // expected-error {{C++ exception handling is not supported with /kernel}}
void g() { try { h(); } catch (int) {} } // expected-error {{C++ exception handling is not supported with /kernel}}
void g2() { try { h(); } catch (...) {} } // expected-error {{C++ exception handling is not supported with /kernel}}
