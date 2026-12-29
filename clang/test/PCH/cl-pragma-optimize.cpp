// The state of #pragma optimize at the end of a precompiled header goes on in
// the source that uses it, and the instances made in the header get that state
// even if it changes later (measured, cl 14.51 /O2 /Yc /Yu, /FA).
// RUN: %clang_cc1 -std=c++17 -triple x86_64-windows-msvc -O2 -disable-llvm-passes -fms-extensions -fms-compatibility -fms-cl-rules -fpch-instantiate-templates -x c++-header -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++17 -triple x86_64-windows-msvc -O2 -disable-llvm-passes -fms-extensions -fms-compatibility -fms-cl-rules -fpch-instantiate-templates -include-pch %t.pch -emit-llvm -o - %s | FileCheck --allow-deprecated-dag-overlap %s

#ifndef HEADER
#define HEADER
extern int g;
template <class T> int instance() { return g + sizeof(T); }
#pragma optimize("", on)
inline int inHeader() { return instance<int>(); }
#pragma optimize("", off)
#else
// CHECK-DAG: define {{.*}} @"?afterHeader@@YAHXZ"() #[[OFF:[0-9]+]]
int afterHeader() { return g; }
#pragma optimize("", on)
// CHECK-DAG: define {{.*}} @"?reset@@YAHXZ"() #[[ON:[0-9]+]]
int reset() { return inHeader() + instance<char>(); }
// CHECK-DAG: define {{.*}} @"??$instance@H@@YAHXZ"() #[[OFFINSTANCE:[0-9]+]]
// CHECK-DAG: define {{.*}} @"??$instance@D@@YAHXZ"() #[[ON]]
// CHECK-DAG: attributes #[[OFF]] = { {{.*optnone}}
// CHECK-DAG: attributes #[[OFFINSTANCE]] = { {{.*optnone}}
// CHECK-DAG: attributes #[[ON]] = { mustprogress nounwind "
#endif
