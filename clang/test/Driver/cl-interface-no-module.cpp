// B13, cl 14.51 (observed): /interface and /internalPartition compile a source
// without a module declaration as an ordinary one: an object and no .ifc.
// REQUIRES: x86-registered-target
// RUN: rm -rf %t && mkdir %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /interface /std:c++20 /Foa.obj -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /internalPartition /std:c++20 /Fob.obj -- %s
// RUN: ls %t | FileCheck %s
// CHECK: a.obj
// CHECK: b.obj
// CHECK-NOT: .ifc

int f(int a) { return a + 1; }
