// cl 14.51 (observed): a noreturn function that reaches its end returns to its
// caller and is not inlined. After a call of a noreturn function the code goes
// on without optimization and after a virtual call; with optimization nothing
// follows, and a __forceinline function runs into an int3.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,O0
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,O2
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck %s --check-prefix=OTHER
// RUN: %clang_cc1 -triple x86_64-pc-linux-gnu -fms-extensions -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck %s --check-prefix=OTHER

extern "C" {
int g;
__declspec(noreturn) void ext(void);

// CHECK-LABEL: define dso_local void @falls_off()
// CHECK-SAME:    #[[RET:[0-9]+]]
// CHECK-NOT:     unreachable
// CHECK:         ret void
// OTHER-LABEL: define dso_local void @falls_off()
// OTHER:         unreachable
__declspec(noreturn) void falls_off(void) { g = 1; }

// CHECK-LABEL: define dso_local{{.*}} i32 @returns_value(
// CHECK-NOT:     unreachable
// CHECK:         ret i32
// OTHER-LABEL: define dso_local{{.*}} i32 @returns_value(
// OTHER-NOT:     ret i32
// OTHER:         unreachable
__declspec(noreturn) int returns_value(int x) { return x; }

// The end cannot be reached: nothing changes.
// CHECK-LABEL: define dso_local void @loops()
// CHECK-SAME:    #[[NORET:[0-9]+]]
// CHECK-NOT:     ret void
// CHECK-LABEL: define
__declspec(noreturn) void loops(void) {
  for (;;)
    ++g;
}

// CHECK-SAME:    dso_local void @caller()
// CHECK:         call void @falls_off()
// O0-NEXT:       store i32 7, ptr @g
// O0:            ret void
// O2-NEXT:       unreachable
// OTHER-LABEL: define dso_local void @caller()
// OTHER:         call void @falls_off()
// OTHER-NEXT:    unreachable
void caller(void) {
  falls_off();
  g = 7;
}

// CHECK-LABEL: define dso_local void @call_ext()
// CHECK:         call void @ext()
// O0-NEXT:       ret void
// O2-NEXT:       unreachable
void call_ext(void) { ext(); }

// O2-LABEL: define dso_local void @without_optimization()
// O2:         call void @ext()
// O2-NEXT:    store i32 {{.*}}7, ptr @g
// O2:         ret void
#pragma optimize("", off)
void without_optimization(void) {
  ext();
  g = 7;
}
#pragma optimize("", on)

__forceinline __declspec(noreturn) void inlined(void) { g = 2; }
// O2-LABEL: define dso_local void @call_inlined()
// O2:         call void @inlined()
// O2-NEXT:    call void @llvm.debugtrap()
// O2-NEXT:    unreachable
void call_inlined(void) { inlined(); }

struct V {
  __declspec(noreturn) virtual void v();
};
// CHECK-LABEL: define dso_local void @call_virtual(
// CHECK:         call void %{{[0-9]+}}(
// CHECK-NOT:     unreachable
// CHECK:         store i32 {{.*}}9, ptr @g
// CHECK:         ret void
// OTHER-LABEL: define dso_local void @call_virtual(
// OTHER:         call void %{{[0-9]+}}(
// OTHER-NEXT:    unreachable
void call_virtual(V *p) {
  p->v();
  g = 9;
}
}

// CHECK-NOT: attributes #[[RET]] = {{.*}} noreturn
// CHECK:     attributes #[[RET]] = {{.*}}noinline
// CHECK:     attributes #[[NORET]] = {{.*}} noreturn
