// CL-EH-NO-UNWIND: C4530 as cl 19.44 (observed): once while it is a warning
// (also with /WX), for every try when it is mapped to an error (/we4530);
// in an external header it follows /external:W<n> (-Wsystem-headers): W0
// silent (the next try is the first), W1..W4 reported there.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -isystem %S/Inputs -fsyntax-only -verify=warn %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -isystem %S/Inputs -fsyntax-only -Werror -verify=wx %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -isystem %S/Inputs -fsyntax-only -Werror=microsoft-eh-no-unwind -verify=we %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -isystem %S/Inputs -fsyntax-only -Wsystem-headers -verify=sys %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -isystem %S/Inputs -fsyntax-only -Werror=microsoft-eh-no-unwind -Wno-microsoft-eh-no-unwind -verify=off %s
// off-no-diagnostics

#include <cl-try-without-eh-ext.h>
// sys-warning@cl-try-without-eh-ext.h:3 {{'try' without '/EHsc'}}
int a1() { try { return g(); } catch (int) { return 1; } } // warn-warning {{'try' without '/EHsc'}} wx-error {{'try' without '/EHsc'}} we-error {{'try' without '/EHsc'}}
int a2() { try { return g(); } catch (...) { return 2; } } // we-error {{'try' without '/EHsc'}}
int a3() { try { return g(); } catch (...) { return 3; } } // we-error {{'try' without '/EHsc'}}
