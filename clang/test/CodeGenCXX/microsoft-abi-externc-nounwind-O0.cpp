// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O0 %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O0 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,O2 %s

// cl /EHsc (-fexternc-nounwind): at /Od a call of an extern "C" function is
// still one that may throw (the caller's catch takes the exception); when
// optimizing it does not throw. In either case an extern "C" function runs no
// destructor when an exception leaves it, unless its body has a try of its own
// (then every destructor of the function runs; cl 19.44, observed).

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

// With a try anywhere in its body the extern "C" function keeps its EH
// cleanups: inside the try (tf), before a try whose catch does not match (tb),
// on a throw after the try (ta), a parameter (tp). A try in a lambda does not
// count (tl), nor does a parameter without a try (tq).
// CHECK-LABEL: define dso_local void @tf(
// CHECK: invoke void @"?thr@@YAXH@Z"(
// CHECK-NEXT: to label %{{.*}} unwind label %[[TFC:ehcleanup]]
// CHECK: [[TFC]]:
// CHECK-NEXT: cleanuppad within none
// CHECK-NEXT: call {{.*}}@"??1D@@Q{{EAA|AE}}@XZ"
// CHECK: ret void
extern "C" void tf(int k) {
  try {
    D d(5);
    thr(k);
  } catch (...) {
  }
}
// CHECK-LABEL: define dso_local void @tb(
// CHECK: invoke void @"?thr@@YAXH@Z"(
// CHECK: cleanuppad within none
// CHECK-NEXT: call {{.*}}@"??1D@@Q{{EAA|AE}}@XZ"
extern "C" void tb(int k) {
  D o(6);
  try {
    thr(k);
  } catch (double) {
  }
}
// CHECK-LABEL: define dso_local void @ta(
// CHECK: invoke void @"?thr@@YAXH@Z"(i32 noundef 0)
// CHECK: invoke void @"?thr@@YAXH@Z"(i32 noundef %{{.*}})
// CHECK-NEXT: to label %{{.*}} unwind label %[[TAC:ehcleanup[0-9]*]]
// CHECK: [[TAC]]:
// CHECK-NEXT: cleanuppad within none
// CHECK-NEXT: call {{.*}}@"??1D@@Q{{EAA|AE}}@XZ"
extern "C" void ta(int k) {
  D o(7);
  try {
    thr(0);
  } catch (...) {
  }
  thr(k);
}
// CHECK-LABEL: define dso_local void @tl(
// CHECK-NOT: cleanuppad
// CHECK: ret void
extern "C" void tl(int k) {
  D o(8);
  [&] {
    try {
      thr(0);
    } catch (...) {
    }
  }();
  thr(k);
}
// CHECK-LABEL: define dso_local void @tp(
// CHECK: invoke void @"?thr@@YAXH@Z"(
// CHECK: cleanuppad within none
// CHECK-NEXT: call {{.*}}@"??1D@@Q{{EAA|AE}}@XZ"
extern "C" void tp(D d, int k) {
  try {
    thr(k);
  } catch (double) {
  }
}
// CHECK-LABEL: define dso_local void @tq(
// CHECK-NOT: cleanuppad
// CHECK: ret void
extern "C" void tq(D d, int k) { thr(k); }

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
