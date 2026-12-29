// CL-RTC: the conversions that cl /RTCc checks (observed, cl 14.51).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-runtime-checks=4 -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-runtime-checks=3 -emit-llvm -disable-llvm-passes -o - %s | FileCheck --check-prefix=OFF %s
// OFF-NOT: _RTC_Check_

// CHECK-LABEL: @i_to_c(
// CHECK: call {{.*}}i8 @_RTC_Check_4_to_1(i32
char i_to_c(int x) { return x; }
// CHECK-LABEL: @i_to_s(
// CHECK: call {{.*}}i16 @_RTC_Check_4_to_2(i32
short i_to_s(int x) { return (short)x; }
// CHECK-LABEL: @s_to_c(
// CHECK: call {{.*}}i8 @_RTC_Check_2_to_1(i16
char s_to_c(short x) { return x; }
// CHECK-LABEL: @ll_to_i(
// CHECK: call {{.*}}i32 @_RTC_Check_8_to_4(i64
int ll_to_i(long long x) { return x; }
// CHECK-LABEL: @ll_to_s(
// CHECK: call {{.*}}i16 @_RTC_Check_8_to_2(i64
short ll_to_s(long long x) { return x; }
// CHECK-LABEL: @ll_to_c(
// CHECK: call {{.*}}i8 @_RTC_Check_8_to_1(i64
char ll_to_c(long long x) { return x; }
// CHECK-LABEL: @p_to_c(
// CHECK: call {{.*}}i8 @_RTC_Check_8_to_1(i64
char p_to_c(int *p) { return (char)(long long)p; }

// Directly nested conversions are one check, from the innermost type.
// CHECK-LABEL: @nested(
// CHECK: call {{.*}}i8 @_RTC_Check_4_to_1(i32
// CHECK-NOT: _RTC_Check_
// CHECK: ret i8
char nested(int x) { return (char)(short)x; }

// The value of a smaller type inside a conversion to a larger one is kept.
// CHECK-LABEL: @widen1(
// CHECK: [[C:%.*]] = call {{.*}}i8 @_RTC_Check_4_to_1(i32
// CHECK: sext i8 [[C]] to i16
// CHECK-NOT: _RTC_Check_
// CHECK: ret i16
short widen1(int x) { return (short)(char)x; }
// CHECK-LABEL: @widen2(
// CHECK: [[S:%.*]] = call {{.*}}i16 @_RTC_Check_8_to_2(i64
// CHECK: zext i16 [[S]] to i32
// CHECK-NOT: _RTC_Check_
// CHECK: ret i32
int widen2(long long x) { return (int)(unsigned short)x; }

struct B {
  unsigned char f : 3;
};
// CHECK-LABEL: @bitfield(
// CHECK: call {{.*}}i8 @_RTC_Check_4_to_1(i32
void bitfield(struct B *b, int i) { b->f = i; }

// CHECK-LABEL: @compound(
// CHECK: call {{.*}}i16 @_RTC_Check_4_to_2(i32
// CHECK-NOT: _RTC_Check_
// CHECK: ret void
void compound(short *s, int i) {
  *s += i;
  *s <<= 1;
  ++*s;
}

// CHECK-LABEL: @none(
// CHECK-NOT: _RTC_Check_
// CHECK: ret void
void none(int i, float f, char *c, _Bool *b) {
  *c = (char)300;
  *c = (char)f;
  *b = i;
  (char)i;
}
