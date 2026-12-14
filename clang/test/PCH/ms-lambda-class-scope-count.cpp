// The count MSVC names lambdas of default arguments and default member
// initializers after (<lambda_N_>) runs over the whole translation unit, the
// precompiled header included. The main file used to count from 1 again, so
// its lambdas got the names of the lambdas of the header and CodeGen emitted
// one body for both (F163: b() called the body of a's lambda).
//
// RUN: %clang_cc1 -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -include %s -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

#ifndef HEADER
#define HEADER

template <typename R> struct Ref {
  void *C;
  R (*CB)(void *, int);
  template <typename L> static R call(void *P, int V) { return (*(L *)P)(V); }
  template <typename L> Ref(L &&F) : C((void *)&F), CB(call<L>) {}
  R operator()(int V) const { return CB(C, V); }
};
inline void a(Ref<void> F = [](int) {}) { F(1); }
struct M {
  int (*P)(int) = [](int V) { return V + 1; };
};

#else

inline int b(Ref<int> F = [](int V) { return V + 41; }) { return F(1); }
int use() {
  a();
  M m;
  return b() + m.P(0);
}

// CHECK-DAG: define {{.*}} @"??R<lambda_1_>@@QEBA@H@Z"(
// CHECK-DAG: define {{.*}} @"??R<lambda_2_>@M@@QEBA@H@Z"(
// CHECK-DAG: define {{.*}} @"??R<lambda_3_>@@QEBA@H@Z"(
// CHECK-DAG: define {{.*}} @"??$call@V<lambda_3_>@@@?$Ref@H@@SAHPEAXH@Z"(

#endif
