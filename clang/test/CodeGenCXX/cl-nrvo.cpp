// cl constructs a returned local variable in the return value with /Zc:nrvo,
// /permissive- and /std:c++20, and otherwise only in optimized functions
// or under #pragma optimize("g", on)
// (measured with cl 19.51).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c -- %s 2>&1 | FileCheck --check-prefix=PRAGMA %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /O2 /Od -- %s 2>&1 | FileCheck --check-prefix=PRAGMA %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /O2 /Og- -- %s 2>&1 | FileCheck --check-prefix=PRAGMA %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /permissive- /permissive -- %s 2>&1 | FileCheck --check-prefix=PRAGMA %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /std:c++20 /O2 /Zc:nrvo /Zc:nrvo- -- %s 2>&1 | FileCheck --check-prefix=NEVER %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /O1 -- %s 2>&1 | FileCheck --check-prefix=OPT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Od /Ox -- %s 2>&1 | FileCheck --check-prefix=OPT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Og -- %s 2>&1 | FileCheck --check-prefix=OPT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /permissive- -- %s 2>&1 | FileCheck --check-prefix=ALWAYS %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /std:c++20 /permissive -- %s 2>&1 | FileCheck --check-prefix=ALWAYS %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Zc:nrvo- /Zc:nrvo -- %s 2>&1 | FileCheck --check-prefix=ALWAYS %s

// NEVER: "-fms-nrvo=never"
// PRAGMA: "-fms-nrvo=pragma"
// OPT: "-fms-nrvo=optimized"
// ALWAYS-NOT: "-fms-nrvo
// ALWAYS-NOT: argument unused

// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm -o - %s -fms-nrvo=never | FileCheck --check-prefixes=CHECK,COPY,OFFCOPY,ONCOPY %s
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm -o - %s -fms-nrvo=pragma | FileCheck --check-prefixes=CHECK,COPY,OFFCOPY,ONELIDE %s
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm -o - %s -fms-nrvo=optimized | FileCheck --check-prefixes=CHECK,ELIDE,OFFCOPY,ONELIDE %s
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,ELIDE,OFFELIDE,ONELIDE %s

struct A {
  A();
  A(const A &);
  ~A();
  int V[4];
};

// CHECK-LABEL: define {{.*}} @"?local@@YA?AUA@@XZ"
// COPY: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// COPY: call {{.*}} @"??1A@@QEAA@XZ"
// ELIDE-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
A local() {
  A a;
  return a;
}

// A temporary is constructed in place in every mode.
// CHECK-LABEL: define {{.*}} @"?temporary@@YA?AUA@@XZ"
// CHECK-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
A temporary() { return A(); }

// CHECK-LABEL: define {{.*}} @"??R<lambda
// COPY: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// ELIDE-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
void useLambda() {
  [] {
    A a;
    return a;
  }();
}

#pragma optimize("g", off)
// CHECK-LABEL: define {{.*}} @"?off@@YA?AUA@@XZ"
// OFFCOPY: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// OFFELIDE-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
A off() {
  A a;
  return a;
}

#pragma optimize("g", on)
// CHECK-LABEL: define {{.*}} @"?on@@YA?AUA@@XZ"
// ONCOPY: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// ONELIDE-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
A on() {
  A a;
  return a;
}

// The empty list goes back to the command line.
#pragma optimize("", on)
// CHECK-LABEL: define {{.*}} @"?reset@@YA?AUA@@XZ"
// COPY: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// ELIDE-NOT: call {{.*}} @"??0A@@QEAA@AEBU0@@Z"
// CHECK: ret void
A reset() {
  A a;
  return a;
}
