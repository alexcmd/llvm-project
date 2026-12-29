// CL-RTC: cl 14.51 uses a precompiled header built with other /RTC letters (C4653, then it compiles; the checks of the command line stay on) and keeps a #pragma runtime_checks off of the header for the code that uses it.
// RUN: split-file %s %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -emit-pch -o %t.pch %t/a.h
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-runtime-checks=3 -include-pch %t.pch -emit-llvm -o - %t/b.c | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -emit-pch -o %t-off.pch %t/off.h
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-runtime-checks=3 -include-pch %t-off.pch -emit-llvm -o - %t/c.c | FileCheck --check-prefix=OFF %s

//--- a.h
int g(int);

//--- b.c
// CHECK-LABEL: define {{.*}} i32 @f(
// CHECK: call void @_RTC_UninitUse(
int f(int c) {
  int x;
  if (c)
    x = 1;
  return x;
}

//--- off.h
#pragma runtime_checks("", off)
int h(void);

//--- c.c
// OFF-LABEL: define {{.*}} i32 @k(
// OFF-NOT: _RTC_UninitUse
// OFF: ret i32
int k(int c) {
  int x;
  if (c)
    x = 1;
  return x;
}
