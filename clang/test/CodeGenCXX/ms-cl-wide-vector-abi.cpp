// CL-WIDE-VECTOR-ABI: cl passes __m256 by address and returns it in YMM0 without
// /arch:AVX too. The definition gets the feature, a call from a function without
// it goes through a thunk that has it.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fcxx-exceptions -fexceptions -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -target-feature +avx -emit-llvm %s -o - | FileCheck %s --check-prefix=AVX
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm %s -o - | FileCheck %s --check-prefix=AVX
// RUN: %if x86-registered-target %{ %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -O2 -S %s -o - | FileCheck %s --check-prefix=ASM %}
// AVX-NOT: openrt.widevec

typedef float V8 __attribute__((vector_size(32)));
struct D { ~D(); };

// CHECK: define {{.*}} <8 x float> @"?twice@@{{.*}} #[[AVXDEF:[0-9]+]]
// ASM-LABEL: "?twice@@
// ASM: vmovaps (%rcx), %ymm0
// ASM: ret
V8 twice(V8 v) { return v; }

V8 ext(int, V8);
extern V8 (*fp)(V8);

// CHECK: define {{.*}} @"?call@@YAXPE{{.*}} #[[PLAIN:[0-9]+]]
// CHECK: call void @"?ext@@{{.*}}.openrt.widevec"(i32 noundef 1, ptr %{{.*}}, ptr %{{.*}})
// CHECK: load <8 x float>, ptr %widevec.tmp
// CHECK: call void @indirect.openrt.widevec(ptr %{{.*}}, ptr %{{.*}}, ptr %{{.*}})
// ASM-LABEL: "?call@@
// ASM-NOT: ymm
// ASM: ret
void call(V8 *p) {
  *p = ext(1, *p);
  *p = fp(*p);
}

// CHECK: define {{.*}} @"?unwind@@
// CHECK: invoke void @"?ext@@{{.*}}.openrt.widevec"
// CHECK-NEXT: to label %[[CONT:widevec.cont[0-9]*]] unwind label
// CHECK: [[CONT]]:
// CHECK-NEXT: load <8 x float>
// CHECK-NEXT: br label
void unwind(V8 *p) {
  D d;
  *p = ext(2, *p);
}

// CHECK: define internal void @"?ext@@{{.*}}.openrt.widevec"(i32 noundef %0, ptr %1, ptr %2) {{.*}}#[[THUNK:[0-9]+]]
// CHECK: load <8 x float>, ptr %1, align 32
// CHECK: call {{.*}}<8 x float> @"?ext@@
// CHECK: store <8 x float> %{{.*}}, ptr %2, align 32
// CHECK: attributes #[[AVXDEF]] = {{.*}}+avx
// CHECK-NOT: attributes #[[PLAIN]] = {{.*}}+avx
