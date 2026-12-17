// cl takes a #pragma optimize list with "g" as the empty list; "s" and "t" do
// not turn optimization off, other letters are skipped with C4918 (level 4).

// RUN: %clang_cc1 -triple x86_64-windows-msvc -O2 -fms-extensions -fms-compatibility -fms-cl-rules -verify -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W3 /WX /Fo%t.obj -- %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /W4 /WX /Fo%t.obj -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W4 /WX /wd4918 /Fo%t.obj -- %s

#pragma optimize("g", off)
// CHECK: define{{.*}} void @g_off(){{.*}} #[[OFF:[0-9]+]]
void g_off(void) {}
#pragma optimize("g", on)
// CHECK: define{{.*}} void @g_on(){{.*}} #[[ON:[0-9]+]]
void g_on(void) {}

#pragma optimize("gt", off)
// CHECK: define{{.*}} void @gt_off(){{.*}} #[[OFF]]
void gt_off(void) {}
#pragma optimize("", on)

#pragma optimize("st", off)
// CHECK: define{{.*}} void @st_off(){{.*}} #[[ON]]
void st_off(void) {}

#pragma optimize("gyy", off) // expected-warning {{invalid character 'y' in '#pragma optimize'}}
// CHECK: define{{.*}} void @gy_off(){{.*}} #[[OFF]]
void gy_off(void) {}
#pragma optimize("", on)

#pragma optimize("y", off) // expected-warning {{invalid character 'y' in '#pragma optimize'}}
// CHECK: define{{.*}} void @y_off(){{.*}} #[[ON]]
void y_off(void) {}

// CHECK: attributes #[[OFF]] = {{{.*}}optnone{{.*}}}
