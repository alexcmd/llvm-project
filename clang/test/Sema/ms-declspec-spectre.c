// CL-SPECTRE: __declspec(spectre(nomitigation)) goes on functions; cl accepts
// it on a struct (no effect) and rejects it on a variable (C2495).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fsyntax-only -verify %s

__declspec(spectre(nomitigation)) int f(int x);
__declspec(spectre(nomitigation)) int f(int x) { return x; }
struct __declspec(spectre(nomitigation)) S { int a; };
__declspec(spectre(nomitigation)) int v; // expected-error {{'spectre' attribute only applies to functions}}
__declspec(spectre(load)) int g(void); // expected-warning {{'spectre' attribute argument not supported: 'load'}}
