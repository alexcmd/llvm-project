// RUN: %clang_cc1 -triple x86_64-windows -fasync-exceptions -fcxx-exceptions -fexceptions -fms-extensions -x c++ -Wno-implicit-function-declaration -O2 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-windows -fasync-exceptions -fcxx-exceptions -fexceptions -fms-extensions -x c++ -Wno-implicit-function-declaration -emit-llvm %s -o - | FileCheck --check-prefix=O0 %s

// -EHa: a try with catch (...) begins with llvm.seh.try.begin; its
// fall-through flow ends with llvm.seh.try.end. Without it the code after an
// empty try in a catch handler stayed in the state of that try at -O2, and a
// structured exception raised there was caught by the try's own catch (...).

extern "C" void RaiseException(unsigned, unsigned, unsigned, const void *);
void thr();
int log(int);

// CHECK-LABEL: define dso_local noundef i32 @"?f@@YAHH@Z"(
// CHECK: catchpad within %{{.*}} [ptr null, i32 0, ptr null]
// CHECK: invoke void @llvm.seh.try.begin()
// CHECK-NEXT: to label %[[BODY:[^ ]+]] unwind label %[[INNER:[^ ]+]]
// CHECK: [[BODY]]:
// CHECK-NEXT: invoke void @llvm.seh.try.end()
// CHECK-NEXT: to label %{{.*}} unwind label %[[INNER]]
// CHECK: [[INNER]]:
// CHECK-NEXT: catchswitch within
// CHECK: call void @RaiseException(
int f(int p) {
  try {
    thr();
  } catch (...) {
    log(131);
    try {
    } catch (...) {
      log(137);
    }
    if (p == 0)
      RaiseException(0xE0000001u, 0, 0, 0);
  }
  return 0;
}

// Only a try with catch (...) has the markers.
// O0-LABEL: define dso_local void @"?g@@YAXXZ"(
// O0-NOT: llvm.seh.try
// O0: ret void
void g() {
  try {
    thr();
  } catch (int) {
    log(1);
  }
}
