// CL-ENUM-CASE-RANGE: cl 19.44 (observed) takes a cast to an unscoped enum
// without a fixed type as it is, also outside the enum's range of values: in a
// case label, constexpr, static_assert and a template argument. A case value
// that names no enumerator in a switch on the enum is C4063 (level 4), with or
// without 'default:', with a note at the enum (F106). Without the cl rules the out-of-range casts stay errors.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W3 /std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=W3 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 /std:c++17 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// W3-NOT: {{\): (warning|error):}}
// W4: warning: case '-1' is not a valid value for switch of enum 'E' [-Wmicrosoft-switch-case-not-in-enum]
// W4: ([[#@LINE+3]],{{[0-9]+}}): note: see declaration of 'E'
// W4-NOT: {{\): error:}}

enum E { A, B, C }; // cl-note 3 {{see declaration of 'E'}}
enum F : int { FA }; // cl-note {{see declaration of 'F'}}

int f(E e) {
  switch (e) {
  case A: return 1;
  case (E)5: return 2; // cl-warning {{case '5' is not a valid value for switch of enum 'E'}} std-error {{case value is not a constant expression}} std-note {{integer value 5 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
  case (E)-1: return 3; // cl-warning {{case '-1' is not a valid value for switch of enum 'E'}} std-error {{case value is not a constant expression}} std-note {{integer value -1 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
  default: return 0;
  }
}

int f2(E e) {
  switch (e) {
  case (E)3: return 4; // cl-warning {{case '3' is not a valid value for switch of enum 'E'}} std-warning {{case value not in enumerated type 'E'}}
  default: return 0;
  }
}

int g(F x) {
  switch (x) { case FA: return 2; case (F)7: return 1; } // cl-warning {{case '7' is not a valid value for switch of enum 'F'}} std-warning {{case value not in enumerated type 'F'}}
  return 0;
}

int h(int i) {
  switch (i) { case (E)8: return 1; } // std-error {{case value is not a constant expression}} std-note {{integer value 8 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
  return 0;
}

constexpr E x = (E)5; // std-error {{constexpr variable 'x' must be initialized by a constant expression}} std-note {{integer value 5 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
static_assert((E)5 == 5, ""); // std-error {{static assertion expression is not an integral constant expression}} std-note {{integer value 5 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
template <int N> struct T { static const int v = N; };
int y = T<(E)9>::v; // std-error {{non-type template argument is not a constant expression}} std-note {{integer value 9 is outside the valid range of values [0, 3] for the enumeration type 'E'}}
