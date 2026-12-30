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
extern "C" int use(int);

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

// A record of one byte with only empty records in it is no variable for /RTCu,
// and the initialization of a closure assigns it. Such a variable gets no scope;
// h and a are variables of /RTCu and share the scope of the block.
struct E {
  bool operator()(int, int) const;
};
struct W {
  E e;
};
struct H {
  E h, l;
};
struct WA {
  E e[2];
};
// CHECK-LABEL: define {{.*}}void @empty_content(
// CHECK-DAG: call void (...) @llvm.fake.use(ptr %{{.*}}), !msvc.rtc.addr
// CHECK-DAG: alloca %class.anon, align 1, !msvc.rtc.var ![[L:[0-9]+]]
// CHECK-DAG: alloca %struct.W, align 1, !msvc.rtc.var ![[W:[0-9]+]]
// CHECK-DAG: alloca %struct.H, align 1, !msvc.rtc.var ![[H:[0-9]+]]
// CHECK-DAG: alloca %struct.WA, align 1, !msvc.rtc.var ![[WA:[0-9]+]]
extern "C" void empty_content() {
  E cmp;
  auto l = [cmp](int a, int b) { return cmp(a, b); };
  W w;
  H h;
  WA a;
  take((int *)&l);
  take((int *)&w);
  take((int *)&h);
  take((int *)&a);
}

// Only the outermost compound of a switch body is never entered. A block inside
// a case is entered through the case, so its variables are checked: cl 14.51
// reports 'x' here (Run-Time Check Failure #3).
// CHECK-LABEL: define {{.*}}void @switch_case_block(
// CHECK-DAG: call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope ![[CS:[0-9]+]]
// CHECK-DAG: %x = alloca i32, align 4, !msvc.rtc.var ![[CX:[0-9]+]]
// PASS-LABEL: define {{.*}}void @switch_case_block(
// PASS: call void @_RTC_UninitUse(ptr @"switch_case_block$rtcName$0")
extern "C" void switch_case_block(int n) {
  switch (n) {
  case 1: {
    int x;
    if (n == 7)
      x = 1;
    use(x);
  }
  }
}
// The metadata is at the end of the module, after every function.
// CHECK-DAG: ![[L]] = !{!"l", i32 1, null}
// CHECK-DAG: ![[W]] = !{!"w", i32 1, null}
// CHECK-DAG: ![[H]] = !{!"h", i32 3, !{{[0-9]+}}
// CHECK-DAG: ![[WA]] = !{!"a", i32 3, !{{[0-9]+}}}
// CHECK-DAG: ![[CX]] = !{!"x", i32 2, ![[CS]]}
// CHECK-DAG: ![[X]] = !{!"x", i32 2, ![[SCOPE]]}
// CHECK-DAG: ![[SCOPE]] = distinct !{}
// CHECK-DAG: ![[P]] = !{!"p", i32 3, !{{[0-9]+}}}
// CHECK-DAG: ![[ANON]] = !{!"$S1", i32 1, null}
