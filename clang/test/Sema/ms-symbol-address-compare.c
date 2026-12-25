// cl 14.51 (observed): in C the comparison of the addresses of two symbols is
// never a constant expression (C2099, C2057); a comparison with null is not
// affected.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -Wno-tautological-compare -verify %s
// RUN: %clang_cc1 -triple x86_64-pc-linux-gnu -fsyntax-only -Wno-tautological-compare -verify=other %s
// other-no-diagnostics

int opt(void);
int opt_def(void) { return 7; }

int x = opt == opt_def; // expected-error {{initializer element is not a compile-time constant}}
int y = opt == opt;
int f(void) {
  static int s = opt != opt_def; // expected-error {{initializer element is not a compile-time constant}}
  return s + (opt == opt_def);
}
