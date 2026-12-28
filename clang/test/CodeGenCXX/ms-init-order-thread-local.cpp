// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ

// As in cl (19.51), the thread_local initializers of a file run in the order of the source, those of inline variables included: 1 2 3.
// The pointer of an inline variable is associative with the variable's COMDAT, and the linker runs the pointers of .CRT$XDU section by section.
// So the other initializers get a __tls_init function for each run between two inline variables.

int f(int);

thread_local int a = f(1);
inline thread_local int b = f(2);
thread_local int c = f(3);

// OBJ:      Section ({{[0-9]+}}) .CRT$XDU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 __tls_init ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XDU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Eb@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XDU {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 __tls_init.1 ({{[0-9]+}})
// OBJ-NEXT: }
