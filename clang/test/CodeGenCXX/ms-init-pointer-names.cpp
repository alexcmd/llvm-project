// The pointer to a dynamic initializer in .CRT$XCU has cl's local symbol
// x$initializer$ (names: cl 14.51 symbols of this file). Variables without
// vague linkage share one entry, which then has a symbol for each of them.
// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -S -o - %s | FileCheck %s --check-prefix=ASM
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -emit-obj -o %t.obj %s
// RUN: llvm-readobj --symbols %t.obj | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -triple i686-windows-msvc -fms-extensions -std=c++17 -S -o - %s | FileCheck %s --check-prefix=X86
// RUN: %clang_cc1 -triple x86_64-windows-gnu -std=c++17 -DGNU -emit-llvm -o - %s | FileCheck %s --check-prefix=GNU

int f();
int g1 = f();
namespace N {
int n1 = f();
}
class A {
  static int priv;
protected:
  static int prot;
public:
  static int pub;
};
int A::priv = f();
int A::prot = f();
int A::pub = f();

inline int iv = f();
template <class T> struct V {
  template <class U> static int mv;
  static int tm;
};
template <class T> template <class U> int V<T>::mv = f();
template <class T> int V<T>::tm = f();
namespace N {
template <class T> int vt = f();
}
int use() { return N::vt<int> + V<char>::mv<long> + V<char>::tm; }
#ifndef GNU
int __declspec(selectany) sa = f();
#pragma init_seg(lib)
int lib1 = f();
#endif

// The entries are in the order in which they run (ms-init-order.cpp, cl 19.51): init_seg(lib) first, then the file in the order of the source (its one function, then the inline and the selectany variable), and last the implicit instantiations.
// IR: @llvm.global_ctors = appending global [7 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 400, ptr @"??__Elib1@@YAXXZ", ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @_GLOBAL__sub_I_ms_init_pointer_names.cpp, ptr null }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Eiv@@YAXXZ", ptr @"?iv@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__Esa@@YAXXZ", ptr @"?sa@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E?$vt@H@N@@YAXXZ", ptr @"??$vt@H@N@@3HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E??$mv@J@?$V@D@@2HA@@YAXXZ", ptr @"??$mv@J@?$V@D@@2HA" }
// IR-SAME: { i32, ptr, ptr } { i32 65535, ptr @"??__E?tm@?$V@D@@2HA@@YAXXZ", ptr @"?tm@?$V@D@@2HA" }]

// GNU-NOT: "ms-init-pointer"

// ASM:      .section .CRT$XCL,
// ASM:      "?lib1$initializer$@@3P6AXXZEA":
// ASM-NEXT: .quad "??__Elib1@@YAXXZ"
// ASM:      "?g1$initializer$@@3P6AXXZEA":
// ASM-NEXT: "?n1$initializer$@N@@3P6AXXZEA":
// ASM-NEXT: "??priv$initializer$@A@@0P6AXXZEA@@3P6AXXZEA":
// ASM-NEXT: "??prot$initializer$@A@@1P6AXXZEA@@3P6AXXZEA":
// ASM-NEXT: "??pub$initializer$@A@@2P6AXXZEA@@3P6AXXZEA":
// ASM-NEXT: .quad _GLOBAL__sub_I_ms_init_pointer_names.cpp
// ASM:      .section .CRT$XCU,{{.*}}associative,"?iv@@3HA"
// ASM:      "?iv$initializer$@@3P6AXXZEA":
// ASM-NEXT: .quad "??__Eiv@@YAXXZ"
// ASM-DAG:  "?sa$initializer$@@3P6AXXZEA":
// ASM-DAG:  "??$vt@H$initializer$@N@@3P6AXXZEA":
// ASM-DAG:  "???$mv@J@?$V@D@@2HA$initializer$@@3P6AXXZEA":
// ASM-DAG:  "??tm$initializer$@?$V@D@@2P6AXXZEA@@3P6AXXZEA":

// OBJ:      Name: ?g1$initializer$@@3P6AXXZEA
// OBJ-NEXT: Value: 0
// OBJ-NEXT: Section: .CRT$XCU
// OBJ-NEXT: BaseType: Null
// OBJ-NEXT: ComplexType: Null
// OBJ-NEXT: StorageClass: Static

// X86:      "?g1$initializer$@@3P6AXXZA":
// X86:      "??priv$initializer$@A@@0P6AXXZA@@3P6AXXZA":
// X86:      "?iv$initializer$@@3P6AXXZA":
// X86-NEXT: .long "??__Eiv@@YAXXZ"
