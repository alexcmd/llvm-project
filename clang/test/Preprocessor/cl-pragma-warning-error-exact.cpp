// CL-PRAGMA-WARNING-EXACT: #pragma warning(error : n) and (default : n) act
// only on clang diagnostics that fire in exactly the cases cl's n does (cl
// 19.44, observed). Where the clang group of n is broader, only the
// diagnostics that have the number n (CLDiagCodes.def) follow: cl accepts a
// C4458 with error : 4459, so the whole -Wshadow group must not become an
// error.
// Without the cl rules error and default are ignored, as in upstream clang.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -Wshadow -Wsign-compare -Wshorten-64-to-32 -Wunreachable-code-return -Wunused-parameter -Wparentheses -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -Wshadow -Wsign-compare -Wshorten-64-to-32 -Wunreachable-code-return -Wunused-parameter -Wparentheses -verify=nocl %s

// Broader groups: C4458 stays a warning, the listed ones are errors.
#pragma warning(error : 4459 4456 4244 4267 4702)
int g;
struct S { int m; void f() { int m = 1; (void)m; } }; // cl-warning {{declaration shadows a field}} nocl-warning {{declaration shadows a field}} cl-note {{previous declaration}} nocl-note {{previous declaration}}
void h() { int x = 1; { int x = 2; (void)x; } (void)x; } // cl-error {{declaration shadows a local variable}} nocl-warning {{declaration shadows a local variable}} cl-note {{previous declaration}} nocl-note {{previous declaration}}
int sh(long long l) { return l; } // cl-error {{implicit conversion loses integer precision}} nocl-warning {{implicit conversion loses integer precision}}
int ur() { return 1; return 2; } // cl-error {{'return' will never be executed}} nocl-warning {{'return' will never be executed}}

// Exact: C4018 is < > <= >=, C4389 is == != (CL-SIGN-COMPARE).
#pragma warning(error : 4018)
bool sc(int i, unsigned u) { return i < u; } // cl-error {{comparison of integers of different signs}} nocl-warning {{comparison of integers of different signs}}
bool se(int i, unsigned u) { return i == u; } // cl-warning {{comparison of integers of different signs}} nocl-warning {{comparison of integers of different signs}}

// Exact: C4100 is -Wunused-parameter.
#pragma warning(error : 4100)
void up(int a) {} // cl-error {{unused parameter 'a'}} nocl-warning {{unused parameter 'a'}}
// default resets to cl's level 4 of C4100: off at the default /W1, over -W.
#pragma warning(default : 4100)
void up2(int b) {} // nocl-warning {{unused parameter 'b'}}

// Exact sub-diagnostic: C4706 is the assignment in a condition, not the rest
// of -Wparentheses.
#pragma warning(error : 4706)
void as(int a, int b, int c) {
  if (a = b) {} // cl-error {{using the result of an assignment as a condition}} nocl-warning {{using the result of an assignment as a condition}} cl-note 2 {{}} nocl-note 2 {{}}
  if (a && b || c) {} // cl-warning {{'&&' within '||'}} nocl-warning {{'&&' within '||'}} cl-note {{}} nocl-note {{}}
}
