// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fms-hashed-lambda-names -verify -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -fsyntax-only -verify=gnu %s

// A class that gets its name from a typedef after its own body gave a closure
// to a template: cl accepts it, and the class has external linkage.
template <class T> void sink(T *) {}
typedef struct { // expected-warning {{anonymous non-C-compatible type given name for linkage purposes by typedef declaration; add a tag name here}} gnu-error {{after its linkage was computed}} gnu-note {{unnamed type used in template argument was declared here}}
  void m() { // expected-note {{type is not C-compatible due to this member declaration}} gnu-note {{type is not C-compatible due to this member declaration}}
    auto l = [] {};
    sink(&l);
  }
} S; // expected-note {{type is given name 'S' for linkage purposes by this typedef declaration}} gnu-note {{type is given name 'S' for linkage purposes by this typedef declaration}}

S g;
extern S e;
// CHECK-DAG: @"?g@@3US@@A" = dso_local global
// CHECK-DAG: @"?e@@3US@@A" = external dso_local global
void use(S *s) {
  s->m();
  e.m();
  sink(s);
}
// CHECK-DAG: define dso_local void @"?use@@YAXPEAUS@@@Z"
// CHECK-DAG: define linkonce_odr dso_local void @"?m@S@@QEAAXXZ"
// CHECK-DAG: define linkonce_odr dso_local void @"??$sink@US@@@@YAXPEAUS@@@Z"

// The methods of an instantiated local class, named as in cl.
template <class T> void tmpl() {
  typedef struct { // expected-warning {{anonymous non-C-compatible type}} gnu-warning {{anonymous non-C-compatible type}}
    void m() {} // expected-note {{type is not C-compatible due to this member declaration}} gnu-note {{type is not C-compatible due to this member declaration}}
  } L; // expected-note {{type is given name 'L'}} gnu-note {{type is given name 'L'}}
  L().m();
}
void use2() { tmpl<int>(); }
// CHECK-DAG: define linkonce_odr dso_local void @"?m@L@?1???$tmpl@H@@YAXXZ@QEAAXXZ"
