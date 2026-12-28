// cl /allowSuper- and /allowIfExists- (cl 14.51: C7691, C7567 with this text).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -verify=off -fms-no-super -fms-no-if-exists %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -verify=on %s
// on-no-diagnostics

struct B { void f(); };
struct D : B {
  void f() { __super::f(); } // off-error {{C7691: '__super' is not supported as '/allowSuper-' was specified}}
};
int g() {
  __if_exists(B::f) { return 1; } // off-error {{C7567: '__if_exists' is not supported with '/permissive-'}}
  __if_not_exists(B::g) { return 2; } // off-error {{C7567: '__if_not_exists' is not supported with '/permissive-'}}
  return 0;
}
