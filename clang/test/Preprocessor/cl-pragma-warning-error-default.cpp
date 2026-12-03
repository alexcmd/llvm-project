// #pragma warning(error : n) makes the mapped warnings errors; default turns
// them on as warnings when cl's level of n is within the /W level
// (_MSVC_WARNING_LEVEL; 1 without it), as cl.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -Wno-unused-variable -fsyntax-only -verify=w1 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -Wno-unused-variable -D_MSVC_WARNING_LEVEL=3L -fsyntax-only -verify=w3 %s

void f1() { int x; }
#pragma warning(default : 4101)
void f2() { int x; } // w3-warning {{unused variable 'x'}}
#pragma warning(error : 4101)
void f3() { int x; } // w1-error {{unused variable 'x'}} w3-error {{unused variable 'x'}}
#pragma warning(disable : 4101)
void f4() { int x; }
