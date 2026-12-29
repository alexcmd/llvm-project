// CL-START-LIFETIME: no call, only the pointer. With type based alias analysis
// the accesses through the old and the new type stay in order.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++23 -fms-predeclare-eh-types -O2 \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,STRICT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++23 -fms-predeclare-eh-types -O2 \
// RUN:   -relaxed-aliasing -emit-llvm -o - %s \
// RUN:   | FileCheck --check-prefixes=CHECK,RELAXED %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++23 -fms-predeclare-eh-types \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefix=O0 %s
// O0-NOT: call{{.*}}start_lifetime
// O0-NOT: asm sideeffect

// CHECK-LABEL: define {{.*}}"?reuse@@YAHPEAH@Z"
// STRICT: store i32 1
// STRICT: asm sideeffect ""{{.*}}~{memory}
// STRICT: store float
// STRICT: load i32
// RELAXED-NOT: asm
// RELAXED: store float
// RELAXED: ret i32 1073741824
int reuse(int *p) {
  *p = 1;
  float *f = __builtin_start_lifetime_as<float>((void *)p);
  *f = 2.0f;
  return *p;
}

int count();
// The element count is evaluated.
// CHECK-LABEL: define {{.*}}"?array@@YAPEAHPEAX@Z"
// CHECK: call {{.*}}"?count@@YAHXZ"
int *array(void *p) {
  return __builtin_start_lifetime_as_array<int>(p, count());
}
