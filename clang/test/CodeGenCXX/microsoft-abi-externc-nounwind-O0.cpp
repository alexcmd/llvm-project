// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O0 %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O0 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O2 %s

// cl /EHsc (-fexternc-nounwind): at /Od a call of an extern "C" function is
// still one that may throw (the caller's catch takes the exception); when
// optimizing it does not throw. In either case an extern "C" function runs no
// destructor when an exception leaves it (cl 19.44, observed).

struct D { D(int); ~D(); };
void thr(int);
extern "C" void cf2(int);

// CHECK-LABEL: define dso_local void @cf(
// CHECK-NOT: cleanuppad
// CHECK: ret void
extern "C" void cf(int k) {
  D d(1);
  thr(k);
}

// CHECK-LABEL: @"?viaC@@YAHH@Z"(
// O0: invoke void @cf2(
// O2: call void @cf2(
// O2-NOT: catchswitch
int viaC(int k) {
  try {
    cf2(k);
  } catch (int e) {
    return 10 + e;
  }
  return 0;
}

// No cleanup runs for it (cl /Od: ~D of the caller not run); without a catch
// around it the call stays nounwind; inside a try it unwinds straight to the
// catch.
// CHECK-LABEL: @"?withCleanup@@YAXXZ"(
// CHECK-NOT: invoke void @cf2(
// CHECK: call void @cf2(i32 noundef 3) #[[NUW:[0-9]+]]
void withCleanup() {
  D d(3);
  cf2(3);
}
// CHECK-LABEL: @"?tryCleanup@@YAXXZ"(
// O0: invoke void @cf2(i32 noundef 4)
// O0-NEXT: to label %{{.*}} unwind label %[[DISP:catch.dispatch]]
// O0: [[DISP]]:
// O0-NEXT: catchswitch within none
// O2: call void @cf2(i32 noundef 4)
void tryCleanup() {
  try {
    D d(4);
    cf2(4);
  } catch (int) {
  }
}

// A builtin keeps its nothrow.
extern "C" void *memcpy(void *, const void *, decltype(sizeof(0)));
// CHECK-LABEL: @"?cp@@YAXP{{E?}}AX0@Z"(
// CHECK-NOT: invoke {{.*}}memcpy
void cp(void *a, void *b) {
  D d(2);
  memcpy(a, b, 4);
  thr(0);
}

// CHECK: attributes #[[NUW]] = { nounwind }
