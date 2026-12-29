// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DPLAIN -emit-llvm -o - %s | FileCheck %s --check-prefix=PLAIN
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DPLAIN -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=PLAIN-OBJ

// As in cl (19.51), the dynamic initializers of a file run in the order of the source, those of inline variables included: 1 2 3 4 6.
// The pointer to the initializer of an inline variable is in an associative section of the variable's COMDAT, and the linker runs the pointers of an object section by section.
// So the other initializers of the file get one function for each run between two inline variables, and the object writer numbers the sections in that order.
// A file without such a run (PLAIN) keeps its one function.

int f(int);

inline constexpr int k = 5;
int a = f(1);
#ifndef PLAIN
inline int b = f(2);
#endif
int c = f(3);
#ifndef PLAIN
inline int d = f(4);
#endif
int e = f(6);

// IR: @llvm.global_ctors = appending global [5 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order.cpp, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Eb@@YAXXZ", ptr @"?b@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order.cpp.1, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Ed@@YAXXZ", ptr @"?d@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order.cpp.2, ptr null }]

// PLAIN: @llvm.global_ctors = appending global [1 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_order.cpp, ptr null }]

// OBJ:      Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order.cpp ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Eb@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order.cpp.1 ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ed@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XCU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order.cpp.2 ({{[0-9]+}})
// OBJ-NEXT: }

// PLAIN-OBJ:      Section ({{[0-9]+}}) .CRT$XCU {
// PLAIN-OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 _GLOBAL__sub_I_ms_init_order.cpp ({{[0-9]+}})
// PLAIN-OBJ-NEXT: }
