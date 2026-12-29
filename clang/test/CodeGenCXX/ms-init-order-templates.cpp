// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ

// As in cl (19.51), the dynamic initializers of a file run in the order of the source: those of inline, selectany and explicitly specialized or instantiated variables at their place.
// Only the implicit instances of variable templates and of static data members of class templates that are not inline run after all the others (v<long> here).
// The whole file prints 1 2 3 6 5 22 7 8 22 with cl.

int f(int);
template <class T> struct S {
  static int m;
};
template <class T> int S<T>::m = f(21);
template <class T> int v = f(22);

int a = f(1);
inline int b = f(2);
int c = f(3);
template <>
int S<char>::m = f(6);
__declspec(selectany) int e = f(5);
template int v<short>;
int g = f(7);
int h = v<long> + f(8);
// cl drops an unreferenced selectany variable under /OPT:REF, initializer included.
int use_e() { return e; }

// IR: @llvm.global_ctors = appending global [8 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order_templates.cpp, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Eb@@YAXXZ", ptr @"?b@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order_templates.cpp.1, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E?m@?$S@D@@2HA@@YAXXZ", ptr @"?m@?$S@D@@2HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Ee@@YAXXZ", ptr @"?e@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E?$v@F@@YAXXZ", ptr @"??$v@F@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order_templates.cpp.2, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E?$v@J@@YAXXZ", ptr @"??$v@J@@3HA" }]

// OBJ:      Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order_templates.cpp ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Eb@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order_templates.cpp.1 ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__E?m@?$S@D@@2HA@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ee@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__E?$v@F@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order_templates.cpp.2 ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__E?$v@J@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
