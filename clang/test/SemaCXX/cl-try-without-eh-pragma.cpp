// CL-EH-NO-UNWIND: C4530 is reported for every try while #pragma
// warning(error|default : 4530) sets it (cl 19.44, observed), once otherwise.
// Without /external:W<n> (-fms-pragma-system-header-not-external) a file with
// #pragma system_header is not external in cl: C4530 is reported there.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fms-eh-no-unwind -std=c++17 -I %S/Inputs -fsyntax-only -verify=sys %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fms-eh-no-unwind -std=c++17 -I %S/Inputs -fms-pragma-system-header-not-external -fsyntax-only -verify=cl %s

#include "cl-pragma-system-header.h"
// cl-warning@cl-pragma-system-header.h:4 {{'try' without '/EHsc'}}
int a1() { try { return g(); } catch (int) { return 1; } } // sys-warning {{'try' without '/EHsc'}}
#pragma warning(disable : 4530)
int a2() { try { return g(); } catch (int) { return 2; } }
#pragma warning(default : 4530)
int a3() { try { return g(); } catch (int) { return 3; } } // sys-warning {{'try' without '/EHsc'}} cl-warning {{'try' without '/EHsc'}}
int a4() { try { return g(); } catch (int) { return 4; } } // sys-warning {{'try' without '/EHsc'}} cl-warning {{'try' without '/EHsc'}}
#pragma warning(error : 4530)
int a5() { try { return g(); } catch (int) { return 5; } } // sys-error {{'try' without '/EHsc'}} cl-error {{'try' without '/EHsc'}}
int a6() { try { return g(); } catch (int) { return 6; } } // sys-error {{'try' without '/EHsc'}} cl-error {{'try' without '/EHsc'}}
