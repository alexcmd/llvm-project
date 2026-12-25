// CL-RTC: what clang tells MSVCRuntimeChecksPass for cl /RTCs and /RTCu.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-runtime-checks=3 -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -emit-llvm -disable-llvm-passes -o - %s | FileCheck --check-prefix=OFF %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-runtime-checks=3 -emit-llvm -o - %s | FileCheck --check-prefix=PASS %s
// The checks are for x64 only.
// RUN: %clang_cc1 -triple aarch64-pc-windows-msvc -std=c++17 -fms-extensions -fms-runtime-checks=3 -emit-llvm -disable-llvm-passes -o - %s | FileCheck --check-prefix=OFF %s
// OFF-NOT: msvc-rtc
// OFF-NOT: msvc.rtc
// OFF-NOT: llvm.fake.use

struct P {
  int a, b;
};
extern "C" void take(int *);

// CHECK-LABEL: define {{.*}}i32 @read(
// CHECK: %x = alloca i32, align 4, !msvc.rtc.var ![[X:[0-9]+]]
// CHECK: call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope ![[SCOPE:[0-9]+]]
// CHECK: call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use
// CHECK-NEXT: load i32, ptr %x, align 4, !msvc.rtc.read
// PASS-LABEL: define {{.*}}i32 @read(
// PASS: call void @_RTC_UninitUse(ptr @"read$rtcName$0")
// PASS: ret i32
extern "C" int read(int c) {
  int x;
  if (c)
    x = 1;
  return x;
}

// CHECK-LABEL: define {{.*}}void @address(
// CHECK: call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.addr
// CHECK: call void @take(ptr
// PASS-LABEL: define {{.*}}void @address(
// PASS: %rtc.frame = alloca <{ i32, i32, i32, i32 }>, align 16
// PASS: call void @_RTC_CheckStackVars(ptr %rtc.frame, ptr @"address$rtcFrameData")
// PASS-NEXT: ret void
extern "C" void address() {
  int x;
  take(&x);
}

// CHECK-LABEL: define {{.*}}i32 @member(
// CHECK: %p = alloca %struct.P, align 4, !msvc.rtc.var ![[P:[0-9]+]]
// CHECK: call void (...) @llvm.fake.use(ptr %p), !msvc.rtc.use
// CHECK: load i32, ptr {{.*}}, !msvc.rtc.read
extern "C" int member() {
  P p;
  return p.b;
}

// Reads that cl does not check: x |= y, x = (x & 1) | y, a value not used.
// CHECK-LABEL: define {{.*}}void @exempt(
// CHECK-NOT: @llvm.fake.use(ptr %x), !msvc.rtc.use
// CHECK: ret void
extern "C" void exempt(int y) {
  int x;
  x |= y;
  x = (x & 1) | y;
  x;
}

// CHECK-LABEL: define {{.*}}void @unnamed(
// CHECK: alloca %union.anon, align 4, !msvc.rtc.var ![[ANON:[0-9]+]]
extern "C" void unnamed() {
  union {
    int i;
    float f;
  };
  i = 1;
}

// CHECK-DAG: ![[X]] = !{!"x", i32 2, ![[SCOPE]]}
// CHECK-DAG: ![[SCOPE]] = distinct !{}
// CHECK-DAG: ![[P]] = !{!"p", i32 3, !{{[0-9]+}}}
// CHECK-DAG: ![[ANON]] = !{!"$S1", i32 1, null}
