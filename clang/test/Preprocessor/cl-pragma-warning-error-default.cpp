// #pragma warning(error : n) makes the exactly mapped warnings errors at any
// /W level; default resets them to cl's level of n: warnings when it is within
// the /W level (_MSVC_WARNING_LEVEL; 1 without it), off above it, as cl.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=w1 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -D_MSVC_WARNING_LEVEL=3L -fsyntax-only -verify=w3 %s

// C4102 (unreferenced label) is level 3.
void f1() { l1:; }
#pragma warning(default : 4102)
void f2() { l2:; } // w3-warning {{unused label 'l2'}}
#pragma warning(error : 4102)
void f3() { l3:; } // w1-error {{unused label 'l3'}} w3-error {{unused label 'l3'}}
#pragma warning(default : 4102)
void f4() { l4:; } // w3-warning {{unused label 'l4'}}
#pragma warning(disable : 4102)
void f5() { l5:; }
