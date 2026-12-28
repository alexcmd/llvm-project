// CL-PRESET: cl /preset<kind> sets local variables without an initializer to
// zero by kind of type; /presetPadding sets the padding of an object to zero
// after its construction. Which variables: cl 14.51 (observed).
// 1 padding, 14 scalars, 48 scalar arrays, 256 aggregates, 512 classes,
// 128 arrays of classes.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - | FileCheck %s --check-prefix=NONE
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=14 | FileCheck %s --check-prefix=SCALAR
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=48 | FileCheck %s --check-prefix=ARRAY
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=256 | FileCheck %s --check-prefix=AGG
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=512 | FileCheck %s --check-prefix=CLASS
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=128 | FileCheck %s --check-prefix=CLASSARRAY
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++14 -emit-llvm %s -o - -fms-preset=1 | FileCheck %s --check-prefix=PAD

struct Agg { char c; int i; };
struct Cls { Cls(); char c; int i; };
struct Dtor { ~Dtor(); int i; };
void use(void *);
Agg make();

// NONE-NOT: memset
// NONE-NOT: store {{.*}} 0, ptr %{{x|p}}

// SCALAR-LABEL: define {{.*}} @"?scalars@@YAXXZ"
// SCALAR-DAG: store i32 0, ptr %x
// SCALAR-DAG: store ptr null, ptr %p
// SCALAR: call void @"?use@@YAXPEAX@Z"
// AGG-LABEL: define {{.*}} @"?scalars@@YAXXZ"
// AGG-NOT: store i32 0
// AGG: ret void
void scalars() {
  int x;
  int *p;
  use(&x);
  use(&p);
}

// ARRAY-LABEL: define {{.*}} @"?array@@YAXXZ"
// ARRAY: call void @llvm.memset{{.*}}(ptr align {{[0-9]+}} %a, i8 0, i64 40, i1 false)
void array() {
  int a[10];
  use(a);
}

// AGG-LABEL: define {{.*}} @"?aggregate@@YAXXZ"
// AGG: call void @llvm.memset{{.*}}(ptr align {{[0-9]+}} %a, i8 0, i64 8, i1 false)
// AGG: call void @"?use@@YAXPEAX@Z"
// CLASS-LABEL: define {{.*}} @"?aggregate@@YAXXZ"
// CLASS-NOT: memset
// CLASS: ret void
void aggregate() {
  Agg a;
  use(&a);
}

// An initialized aggregate: all bytes first, or the padding afterwards.
// AGG-LABEL: define {{.*}} @"?list@@YAXDH@Z"
// AGG: call void @llvm.memset{{.*}}(ptr align {{[0-9]+}} %a, i8 0, i64 8, i1 false)
// PAD-LABEL: define {{.*}} @"?list@@YAXDH@Z"
// PAD: store i32 %{{.*}}, ptr %i
// PAD: [[P:%.*]] = getelementptr i8, ptr %a, i32 1
// PAD: store i8 0, ptr [[P]]
// PAD: call void @"?use@@YAXPEAX@Z"
void list(char c, int i) {
  Agg a = {c, i};
  use(&a);
}

// CLASS-LABEL: define {{.*}} @"?object@@YAXXZ"
// CLASS: call void @llvm.memset{{.*}}(ptr align {{[0-9]+}} %c, i8 0, i64 8, i1 false)
// CLASS: call {{.*}} @"??0Cls@@QEAA@XZ"
// PAD-LABEL: define {{.*}} @"?object@@YAXXZ"
// PAD: call {{.*}} @"??0Cls@@QEAA@XZ"
// PAD: store i8 0
// PAD: call void @"?use@@YAXPEAX@Z"
void object() {
  Cls c;
  use(&c);
}

// CLASSARRAY-LABEL: define {{.*}} @"?objects@@YAXXZ"
// CLASSARRAY: call void @llvm.memset{{.*}}(ptr align {{[0-9]+}} %c, i8 0, i64 16, i1 false)
// CLASSARRAY: call {{.*}} @"??0Cls@@QEAA@XZ"
void objects() {
  Cls c[2];
  use(c);
}

// Neither the result of a call nor an aggregate with a destructor.
// AGG-LABEL: define {{.*}} @"?other@@YAXXZ"
// AGG-NOT: memset
// AGG: ret void
void other() {
  Agg a = make();
  Dtor d;
  use(&a);
  use(&d);
}
