// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -std=c++17 -triple x86_64-pc-windows-msvc -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -std=c++17 -triple x86_64-pc-windows-msvc -O2 -ffunction-sections -emit-obj %s -o %t.obj
// RUN: llvm-readobj --symbols %t.obj | FileCheck %s --check-prefix=OBJ

// As in cl, the dynamic initializer of an inline variable (or inline static
// data member, or static data member of a template) is an internal function.
// Its .CRT$XCU entry is associative with the variable, so one entry per
// variable is kept whichever object's copy the linker takes.

int f();

inline int iv = f();
struct C {
  static inline int cs = f();
};
template <class T> struct TC {
  static int ts;
};
template <class T> int TC<T>::ts = f();

int use() { return iv + C::cs + TC<int>::ts; }

// CHECK-DAG: { i32 65535, ptr @"??__Eiv@@YAXXZ", ptr @"?iv@@3HA" }
// CHECK-DAG: { i32 65535, ptr @"??__E?cs@C@@2HA@@YAXXZ", ptr @"?cs@C@@2HA" }
// CHECK-DAG: { i32 65535, ptr @"??__E?ts@?$TC@H@@2HA@@YAXXZ", ptr @"?ts@?$TC@H@@2HA" }

// CHECK-DAG: define internal void @"??__Eiv@@YAXXZ"() {{.*}}comdat($"?iv@@3HA")
// CHECK-DAG: define internal void @"??__E?cs@C@@2HA@@YAXXZ"() {{.*}}comdat($"?cs@C@@2HA")
// CHECK-DAG: define internal void @"??__E?ts@?$TC@H@@2HA@@YAXXZ"() {{.*}}comdat($"?ts@?$TC@H@@2HA")

// OBJ:      Name: ??__Eiv@@YAXXZ
// OBJ-NEXT: Value: 0
// OBJ-NEXT: Section: .text
// OBJ-NEXT: BaseType:
// OBJ-NEXT: ComplexType: Function
// OBJ-NEXT: StorageClass: Static
// OBJ:      Name: ??__E?cs@C@@2HA@@YAXXZ
// OBJ-NEXT: Value: 0
// OBJ-NEXT: Section: .text
// OBJ-NEXT: BaseType:
// OBJ-NEXT: ComplexType: Function
// OBJ-NEXT: StorageClass: Static
