// cl accepts a reference member that a constructor binds to a temporary, without
// a warning at /W4. The temporary lives in the frame of the constructor and is
// never destroyed (measured, cl 14.51: one constructor call, no destructor call,
// and the constructor body reads the value). A reference inside a member binds
// to an ordinary temporary, destroyed at the end of the initializer.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-cl-rules -O2 -disable-llvm-passes -emit-llvm -verify=cl -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-cl-rules -Wmicrosoft-dangling-member -fsyntax-only -verify=warn %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fsyntax-only -verify=std %s
// cl-no-diagnostics

struct I {
  int v;
  I(int);
  ~I();
};
void body(int);

// CHECK-LABEL: define {{.*}} @"??0Default@@QEAA@XZ"
// CHECK: call {{.*}} @"??0I@@QEAA@H@Z"
// CHECK-NOT: call void @llvm.lifetime.end
// CHECK-NOT: call {{.*}} @"??1I@@QEAA@XZ"
// CHECK: call {{.*}} @"?body@@YAXH@Z"
// CHECK-NOT: call {{.*}} @"??1I@@QEAA@XZ"
// CHECK: ret ptr
struct Default {
  const I &g = 1; // std-note {{initializing field 'g' with default member initializer}}
  Default();
};
Default::Default() { body(g.v); } // warn-warning {{reference member 'g' binds to a temporary object; cl accepts this}} \
                                  // std-error {{reference member 'g' binds to a temporary object whose lifetime would be shorter}}

// CHECK-LABEL: define {{.*}} @"??0Written@@QEAA@XZ"
// CHECK: call {{.*}} @"??0I@@QEAA@H@Z"
// CHECK-NOT: call {{.*}} @"??1I@@QEAA@XZ"
// CHECK: ret ptr
struct Written {
  const I &g; // std-note {{here}}
  Written();
};
Written::Written() : g(1) {} // warn-warning {{reference member 'g' binds}} std-error {{reference member 'g' binds}}

// CHECK-LABEL: define {{.*}} @"??0Nested@@QEAA@XZ"
// CHECK: call {{.*}} @"??0I@@QEAA@H@Z"
// CHECK: call {{.*}} @"??1I@@QEAA@XZ"
// CHECK: ret ptr
struct Ref { const I &g; };
struct Nested {
  Ref r; // std-note {{here}}
  Nested();
};
Nested::Nested() : r{1} {} // warn-warning {{reference subobject of member 'r' binds}} std-error {{reference subobject of member 'r' binds}}
