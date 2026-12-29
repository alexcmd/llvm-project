// CL-RTC: #pragma runtime_checks (observed, cl 14.51). The function attribute
// "msvc-rtc" holds the checks of a function.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-runtime-checks=7 -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s

// CHECK: define {{.*}}void @all() [[SUC:#[0-9]+]]
extern "C" void all() {}

#pragma runtime_checks("s", off)
// CHECK: define {{.*}}void @no_s() [[UC:#[0-9]+]]
extern "C" void no_s() {}

// An unknown letter is ignored.
#pragma runtime_checks("cX", off)
// CHECK: define {{.*}}void @no_sc() [[U:#[0-9]+]]
extern "C" void no_sc() {}

#pragma runtime_checks("", restore)
// CHECK: define {{.*}}void @restored() [[SUC]]
extern "C" void restored() {}

#pragma runtime_checks("", off)
// CHECK: define {{.*}}void @none() [[NONE:#[0-9]+]]
extern "C" void none() {}
#pragma runtime_checks("", restore)

// For a member function defined in its class the end of the class counts.
struct S {
  __declspec(noinline) void member() {}
#pragma runtime_checks("s", off)
};
#pragma runtime_checks("", restore)
// CHECK: define {{.*}}void @use(ptr {{.*}}) [[SUC]]
extern "C" void use(S *s) { s->member(); }
// CHECK: define {{.*}}void @"?member@S@@QEAAXXZ"(ptr {{.*}}) [[UC]]

// CHECK-DAG: attributes [[SUC]] = { {{.*}}"msvc-rtc"="suc"
// CHECK-DAG: attributes [[UC]] = { {{.*}}"msvc-rtc"="uc"
// CHECK-DAG: attributes [[U]] = { {{.*}}"msvc-rtc"="u"
// CHECK-NOT: attributes [[NONE]] = { {{.*}}"msvc-rtc"
