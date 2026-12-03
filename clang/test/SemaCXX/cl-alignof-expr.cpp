// cl 19.44 (observed): alignof takes a type only (C2061 for an expression);
// __alignof takes a type or an identifier, not another expression (C2143);
// __alignof__ is not a keyword (C3861; kept with Clang identity).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++20 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -DIDENTITY -fsyntax-only -verify=id %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -fsyntax-only -verify=std %s

int gp;
struct S { int m; };
int a1 = alignof(gp); // id-error {{'alignof' requires a type}} cl-error {{'alignof' requires a type}} std-warning {{'alignof' applied to an expression is a GNU extension}}
int a2 = alignof(gp + 1); // id-error {{'alignof' requires a type}} cl-error {{'alignof' requires a type}} std-warning {{GNU extension}}
int a3 = __alignof(gp);
int a4 = __alignof(gp + 1); // id-error {{requires an identifier}} cl-error {{'__alignof' of an expression requires an identifier}}
int a5 = alignof(int);
int a6 = alignof(S::m); // id-error {{'alignof' requires a type}} cl-error {{'alignof' requires a type}} std-warning {{GNU extension}}
int a7 = __alignof(S);
int a8 = alignof(S);
int a9 = __alignof__(int); // cl-error {{use of undeclared identifier '__alignof__'}}
