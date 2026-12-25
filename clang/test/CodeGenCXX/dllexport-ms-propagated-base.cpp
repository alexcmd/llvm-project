// cl 14.51 (observed): a template that is exported only because an exported
// class derives from it exports neither its static data members initialized in
// the class nor its implicit move constructor, and is exported in spite of an
// 'extern template'. A template that is exported itself exports them.
// RUN: %clang_cc1 -std=c++17 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -emit-llvm -o - %s > %t.ll
// RUN: FileCheck %s --input-file=%t.ll --implicit-check-not='dllexport{{.*}}{{inclass|inl}}@?$Prop@H' --implicit-check-not='dllexport{{.*}}??0?${{Prop|Ext}}@H@@QEAA@$$QEAU0@@Z'

struct NonTrivial {
  NonTrivial();
  NonTrivial(NonTrivial &&);
  NonTrivial(const NonTrivial &);
};

template <class T> struct Prop {
  static const int inclass = 5;
  static inline int inl = 6;
  static int outside;
  void f() {}
  NonTrivial m;
};
template <class T> int Prop<T>::outside = 7;
struct __declspec(dllexport) D1 : Prop<int> {};

template <class T> struct __declspec(dllexport) Own {
  static const int inclass = 5;
  static inline int inl = 6;
  void f() {}
};
struct __declspec(dllexport) D2 : Own<int> {};
Own<int> own;

template <class T> struct Ext {
  static int dv;
  void f() {}
  virtual void g() {}
};
template <class T> int Ext<T>::dv = 8;
extern template struct Ext<int>;
struct __declspec(dllexport) D3 : Ext<int> {};

// CHECK-DAG: @"?outside@?$Prop@H@@2HA" = weak_odr dso_local dllexport global i32 7
// CHECK-DAG: @"?inclass@?$Own@H@@2HB" = weak_odr dso_local dllexport constant i32 5
// CHECK-DAG: @"?inl@?$Own@H@@2HA" = weak_odr dso_local dllexport global i32 6
// CHECK-DAG: @"?dv@?$Ext@H@@2HA" = weak_odr dso_local dllexport global i32 8

// CHECK-DAG: define weak_odr dso_local dllexport void @"?f@?$Prop@H@@QEAAXXZ"(
// CHECK-DAG: define weak_odr dso_local dllexport {{.*}} @"??0?$Prop@H@@QEAA@AEBU0@@Z"(
// CHECK-DAG: define weak_odr dso_local dllexport void @"?f@?$Ext@H@@QEAAXXZ"(
// CHECK-DAG: define weak_odr dso_local dllexport void @"?g@?$Ext@H@@UEAAXXZ"(
