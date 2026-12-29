// cl compiles the instances of a template with the #pragma optimize state at
// the end of the translation unit, those with a deduced return type with that
// at their first use, and a lambda with that where it is written (measured with
// cl 14.51).
// RUN: %clang_cc1 -std=c++17 -triple x86_64-windows-msvc -O2 -disable-llvm-passes -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm -o - %s | FileCheck %s

int g;
#pragma optimize("", off)
template <class T> int before() { return g + sizeof(T); }
template <class T> auto deducedBefore() { return g + sizeof(T); }
template <class T> struct S {
  int in() { return g + sizeof(T); }
  int out();
};
template <class T> int S<T>::out() { return g; }
// CHECK-DAG: define {{.*}} @"?user@@YAHXZ"() #[[OFF:[0-9]+]]
// CHECK-DAG: define {{.*}} @"??R<lambda_{{.*}}user@@{{.*}}) #[[OFFLAMBDA:[0-9]+]]
int user() {
  return [] { return g; }();
}
#pragma optimize("", on)
int use() {
  S<int> s;
  return before<int>() + deducedBefore<int>() + s.in() + s.out();
}
#pragma optimize("", off)
template <class T> auto deducedAfter() { return g + sizeof(T); }
int useAfter() { return deducedAfter<int>(); }
#pragma optimize("", on)

// An explicit instantiation is no exception.
#pragma optimize("", off)
template <class T> int explicitly() { return g + sizeof(T); }
template int explicitly<int>();
#pragma optimize("", on)
// CHECK-DAG: define {{.*}} @"??$explicitly@H@@YAHXZ"() #[[ON]]

// CHECK-DAG: define {{.*}} @"??$before@H@@YAHXZ"() #[[ON:[0-9]+]]
// CHECK-DAG: define {{.*}} @"??$deducedBefore@H@@YA?A{{.*}}XZ"() #[[ON]]
// CHECK-DAG: define {{.*}} @"??$deducedAfter@H@@YA?A{{.*}}XZ"() #[[OFFAUTO:[0-9]+]]
// CHECK-DAG: define {{.*}} @"?in@?$S@H@@QEAAHXZ"({{.*}}) #[[ONIN:[0-9]+]]
// CHECK-DAG: define {{.*}} @"?out@?$S@H@@QEAAHXZ"({{.*}}) #[[ON]]
// CHECK-DAG: attributes #[[OFF]] = {{{.*}} optnone
// CHECK-DAG: attributes #[[OFFLAMBDA]] = {{{.*}} optnone
// CHECK-DAG: attributes #[[OFFAUTO]] = {{{.*}} optnone
// CHECK-DAG: attributes #[[ON]] = { mustprogress nounwind "
// CHECK-DAG: attributes #[[ONIN]] = { inlinehint mustprogress nounwind "
