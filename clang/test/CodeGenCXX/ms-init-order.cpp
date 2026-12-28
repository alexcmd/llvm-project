// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -S -o %t.s %s
// RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj -o %t2.obj %t.s
// RUN: llvm-readobj -r %t2.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DPLAIN -emit-llvm -o - %s | FileCheck %s --check-prefix=PLAIN

// The initializers of a file run in the order of the source, also those of
// inline variables, whose entries are associative with the variable. The
// entries are in the order of cl 19.51. Implicit instances of variable
// templates and static data members of class templates come last.

int f(int);
template <class T> struct S {
  static int m;
#ifndef PLAIN
  static inline int n = f(20);
#endif
};
template <class T> int S<T>::m = f(21);
template <class T> int v = f(22);

int a = f(1);
#ifndef PLAIN
inline int b = f(2);
#endif
static int c = f(3);
int d = f(4);
#ifndef PLAIN
__declspec(selectany) int e = f(5);
template <> int S<char>::m = f(6);
#endif
int g = f(7);
#ifndef PLAIN
template int v<short>;
#endif
template struct S<int>;
int h = v<long> + f(8);

#ifndef PLAIN
thread_local int ta = f(1);
thread_local int tb = f(2);
inline thread_local int tc = f(3);
thread_local int td = f(4);
#endif

// CHECK-DAG:  @"__tls_init$initializer$" = internal constant ptr @__tls_init, section ".CRT$XDU" [[ATTR:#[0-9]+]]
// CHECK-DAG:  @"??__Etc@@YAXXZ$initializer$" = internal constant ptr @"??__Etc@@YAXXZ", section ".CRT$XDU", comdat($"?tc@@3HA") [[ATTR]]
// CHECK-DAG:  @"__tls_init.1$initializer$" = internal constant ptr @__tls_init.1, section ".CRT$XDU" [[ATTR]]

// CHECK-DAG:  @llvm.global_ctors = appending global [12 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @"??__Ea@@YAXXZ", ptr null }, { i32, ptr, ptr } { i32 65535, ptr @"??__Eb@@YAXXZ", ptr @"?b@@3HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__Ec@@YAXXZ", ptr null }, { i32, ptr, ptr } { i32 65535, ptr @"??__Ed@@YAXXZ", ptr null }, { i32, ptr, ptr } { i32 65535, ptr @"??__Ee@@YAXXZ", ptr @"?e@@3HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__E?m@?$S@D@@2HA@@YAXXZ", ptr @"?m@?$S@D@@2HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__Eg@@YAXXZ", ptr null }, { i32, ptr, ptr } { i32 65535, ptr @"??__E?$v@F@@YAXXZ", ptr @"??$v@F@@3HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__E?n@?$S@H@@2HA@@YAXXZ", ptr @"?n@?$S@H@@2HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__Eh@@YAXXZ", ptr null }, { i32, ptr, ptr } { i32 65535, ptr @"??__E?m@?$S@H@@2HA@@YAXXZ", ptr @"?m@?$S@H@@2HA" }, { i32, ptr, ptr } { i32 65535, ptr @"??__E?$v@J@@YAXXZ", ptr @"??$v@J@@3HA" }]

// The linker may drop an unreferenced selectany variable and its initializer,
// but no inline one, thread_local or not.
// CHECK-DAG:  @llvm.compiler.used = appending global [1 x ptr] [ptr @"?e@@3HA"]
// CHECK-DAG:  @llvm.used = {{.*}}ptr @"?b@@3HA"{{.*}}ptr @"?tc@@3HA"

// CHECK-NOT:   _GLOBAL__sub_I
// CHECK-LABEL: define internal void @__tls_init()
// CHECK:       call void @"??__Eta@@YAXXZ"()
// CHECK-NEXT:  call void @"??__Etb@@YAXXZ"()
// CHECK-NEXT:  ret void
// CHECK-LABEL: define internal void @__tls_init.1()
// CHECK:       call void @"??__Etd@@YAXXZ"()
// CHECK-NEXT:  ret void
// CHECK:       attributes [[ATTR]] = { "ms-init-order" }

// OBJ-DAG:   .CRT$XCU {
// OBJ:         ADDR64 ??__Ea@@YAXXZ
// OBJ-NEXT:  }
// OBJ-NEXT:  .CRT$XCU {
// OBJ-NEXT:    ADDR64 ??__Eb@@YAXXZ
// OBJ-NEXT:  }
