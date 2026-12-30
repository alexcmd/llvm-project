// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=1 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=2 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=3 -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=OBJ

// As in cl (19.51), the initializers of a '#pragma init_seg' segment run in the order of the source, those of inline variables included: 1 2 3 4 5.
// The pointer of an inline variable is associative with the variable's COMDAT, and the linker runs the pointers of the segment section by section.
// So the other pointers get a section of their own behind each associative one.

#if SEG == 1
#pragma init_seg(compiler)
#elif SEG == 2
#pragma init_seg(lib)
#else
#pragma init_seg(".CRT$XCM")
#endif

int f(int);

int a = f(1);
inline int b = f(2);
int c = f(3);
inline int d = f(4);
int e = f(5);

// OBJ:      Section ({{[0-9]+}}) .CRT$XC{{[CLMC]}} {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ea@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XC{{[CLMC]}} {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Eb@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XC{{[CLMC]}} {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ec@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XC{{[CLMC]}} {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ed@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
// OBJ-NEXT: Section ({{[0-9]+}}) .CRT$XC{{[CLMC]}} {
// OBJ-NEXT:   0x0 IMAGE_REL_AMD64_ADDR64 ??__Ee@@YAXXZ ({{[0-9]+}})
// OBJ-NEXT: }
