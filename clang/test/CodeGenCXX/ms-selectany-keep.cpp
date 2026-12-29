// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -O2 -emit-llvm -o - %s | FileCheck %s --check-prefix=OPT
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj --coff-directives %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=NOCOMPAT

int f();

// As in cl (19.51), a selectany variable that is neither inline nor a template instantiation gets no /INCLUDE from the compiler.
// So /OPT:REF drops an unread one with its initializer (1 3 m) and /OPT:NOREF keeps it (1 5 3 m); an inline one and the selectany member of a template instantiation always run (1 5 m).
// Each kind was measured in a file of its own with cl, link.exe and /Od, /O2, /O2 /Gw.
// Without -fms-compatibility every one is in llvm.used, as before.

__declspec(selectany) int e = f();
inline __declspec(selectany) int i = f();

template <class T> struct D {
  static int s;
};
template <class T> __declspec(selectany) int D<T>::s = f();
template struct D<int>;

int use_e() { return e + i + D<int>::s; }

// CHECK-DAG: @llvm.compiler.used = appending global [1 x ptr] [ptr @"?e@@3HA"], section "llvm.metadata"
// CHECK-DAG: @llvm.used = appending global [2 x ptr] [ptr @"?i@@3HA", ptr @"?s@?$D@H@@2HA"], section "llvm.metadata"
// CHECK-DAG: { i32 65535, ptr @"??__Ee@@YAXXZ", ptr @"?e@@3HA" }

// OPT-DAG: @llvm.compiler.used = appending global [1 x ptr] [ptr @"?e@@3HA"], section "llvm.metadata"
// OPT-DAG: @llvm.used = appending global [2 x ptr] [{{.*}}ptr @"?i@@3HA"{{.*}}ptr @"?s@?$D@H@@2HA"{{.*}}], section "llvm.metadata"
// OPT-DAG: ptr @"?e@@3HA" }

// OBJ-NOT: /INCLUDE:"?e@@3HA"
// OBJ: Directive(s):{{.*}}/INCLUDE:"?i@@3HA"{{.*}}/INCLUDE:"?s@?$D@H@@2HA"

// NOCOMPAT: @llvm.used = appending global [3 x ptr] [ptr @"?e@@3HA", ptr @"?i@@3HA", ptr @"?s@?$D@H@@2HA"], section "llvm.metadata"
// NOCOMPAT-NOT: llvm.compiler.used
