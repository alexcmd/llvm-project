// cl constructs an init-capture from a class prvalue in a temporary and moves
// that into the closure: always with the legacy lambda processor (/Zc:lambda-),
// otherwise if the initializer names a local variable, a parameter or a member,
// or is a conditional or comma expression. Measured with cl 14.51, /Od and /O2.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++14 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,LEGACY %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,LEGACY %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 /permissive- -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,CONF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,CONF %s

struct C {
  C();
  C(int);
  C(const C &);
  C(C &&);
  ~C();
};
C make();
int k;

// CHECK-LABEL: define {{.*}} @"?call@@YAXXZ"
// LEGACY: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CONF-NOT: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
void call() {
  auto l = [x = make()] {};
}

// CHECK-LABEL: define {{.*}} @"?construct@@YAXXZ"
// LEGACY: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CONF-NOT: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
void construct() {
  auto l = [x = C(1)] {};
}

// CHECK-LABEL: define {{.*}} @"?parameter@@YAXH@Z"
// CHECK: call {{.*}} @"??0C@@QEAA@H@Z"
// CHECK: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
void parameter(int n) {
  auto l = [x = C(n)] {};
}

// CHECK-LABEL: define {{.*}} @"?conditional@@YAXXZ"
// CHECK: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
void conditional() {
  auto l = [x = k ? C() : C(1)] {};
}

// CHECK-LABEL: define {{.*}} @"?comma@@YAXXZ"
// LEGACY: call {{.*}} @"??0C@@QEAA@AEBU0@@Z"
// CONF: call {{.*}} @"??0C@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
void comma() {
  auto l = [x = (k++, C())] {};
}

// No second constructor call for an object.
// CHECK-LABEL: define {{.*}} @"?object@@YAXAEAUC@@@Z"
// CHECK: call {{.*}} @"??0C@@QEAA@AEBU0@@Z"
// CHECK-NOT: call {{.*}} @"??0C@@
// CHECK: ret void
void object(C &c) {
  auto l = [x = c] {};
}
