// F194: the address of an explicit object member function as a template argument crashed the Microsoft mangler: it was
// mangled as a pointer to member, but it is a plain function pointer. Names measured with cl 19.51 /std:c++latest.
// RUN: %clang_cc1 -std=c++23 -triple x86_64-pc-windows-msvc -fms-compatibility-version=19.51.36231 -fms-compatibility -fms-extensions -emit-llvm -o - %s | FileCheck %s

struct Ex {
  void e(this Ex &) {}
  int c(this const Ex &, int) { return 1; }
  template <class S> void t(this S &&) {}
  void twice(this Ex &, Ex &) {}
  void n() {}
  static void s(Ex &) {}
  void ptr(this Ex &, int *, Ex &, int *) {}
  void val(this Ex, Ex, Ex) {}
  void fn(this Ex &, void (*)(Ex &, Ex &), Ex &, void (*)(Ex &)) {}
  void m(this Ex &, int *, int *) {}
};
void fi(int *, int *) {}
template <auto... P> void w() {}
namespace N {
struct In {
  void e(this In) {}
};
}

template <void (*P)(Ex &)> struct X { void m() {} };
template <auto P> struct W { void m() {} };
template <auto P> void ft() {}
struct CF { void (*p)(Ex &); };
template <CF P> struct Y { void m() {} };

void use(Ex &x) {
  // CHECK-DAG: define {{.*}} @"?m@?$X@$1?e@Ex@@SAX_VAEAU2@@Z@@QEAAXXZ"(
  X<&Ex::e>().m();
  // CHECK-DAG: define {{.*}} @"?m@?$W@$MP6AXAEAUEx@@@Z1?e@1@SAX0@Z@@QEAAXXZ"(
  W<&Ex::e>().m();
  // CHECK-DAG: define {{.*}} @"?m@?$Y@$2UCF@@P6AXAEAUEx@@@ZE?e@2@SAX0@Z@@@QEAAXXZ"(
  Y<CF{&Ex::e}>().m();
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AXAEAUEx@@@Z1?e@1@SAX0@Z@@YAXXZ"(
  ft<&Ex::e>();
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AHAEBUEx@@H@Z1?c@1@SAH0H@Z@@YAXXZ"(
  ft<&Ex::c>();
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AXUIn@N@@@Z1?e@12@SAX0@Z@@YAXXZ"(
  ft<&N::In::e>();
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AXAEAUEx@@@Z1??$t@AEAUEx@@@1@SAX0@Z@@YAXXZ"(
  ft<&Ex::t<Ex &>>();
  // Implicit object and static member functions are as before.
  // CHECK-DAG: define {{.*}} @"??$ft@$MP8Ex@@EAAXXZ1?n@1@QEAAXXZ@@YAXXZ"(
  ft<&Ex::n>();
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AXAEAUEx@@@Z1?s@1@SAX0@Z@@YAXXZ"(
  ft<&Ex::s>();
  // The parameters after an explicit object parameter do not refer back to slot 0.
  // CHECK-DAG: define {{.*}} @"?twice@Ex@@SAX_VAEAU1@AEAU1@@Z"(
  x.twice(x);
  // CHECK-DAG: define {{.*}} @"?ptr@Ex@@SAX_VAEAU1@PEAHAEAU1@1@Z"(
  x.ptr(0, x, 0);
  // CHECK-DAG: define {{.*}} @"?val@Ex@@SAX_VU1@U1@1@Z"(
  x.val(x, x);
  // CHECK-DAG: define {{.*}} @"?fn@Ex@@SAX_VAEAU1@P6AX00@ZAEAU1@P6AX0@Z@Z"(
  x.fn(0, x, 0);
  // CHECK-DAG: define {{.*}} @"??$ft@$MP6AXAEAUEx@@0@Z1?twice@1@SAX0AEAU1@@Z@@YAXXZ"(
  ft<&Ex::twice>();
  // CHECK-DAG: define {{.*}} @"??$w@$MP6AXPEAH0@Z1?fi@@YAX00@Z$MP6AXAEAUEx@@00@Z1?m@2@SAX1PEAH2@Z$MP6AX00@Z1?1@YAX00@Z@@YAXXZ"(
  w<&fi, &Ex::m, &fi>();
  // CHECK-DAG: define {{.*}} @"??$w@$MP6AXAEAUEx@@0@Z1?twice@1@SAX0AEAU1@@Z$MP6AX00@Z1?21@SAX01@Z@@YAXXZ"(
  w<&Ex::twice, &Ex::twice>();
}
