// Which returned variables cl constructs in the return value when it does that
// (/Zc:nrvo, /permissive-, /std:c++20, optimization): none if any return
// statement returns something else than an eligible variable, also a dead one;
// the variable if all return the same one; of several variables all, unless the
// function has a try block or control can get from the declaration of one of
// them to that of another (measured with cl 14.51; the numbers of copies and
// moves are visible to the program).

// RUN: %clang_cc1 -std=c++17 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fcxx-exceptions -fexceptions -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,BRACE %s
// RUN: %clang_cc1 -std=c++17 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fcxx-exceptions -fexceptions -fms-nrvo=pragma -DPRAGMA -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,BRACE %s
// RUN: %clang_cc1 -std=c++23 -triple x86_64-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fcxx-exceptions -fexceptions -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,BRACE23 %s

struct A {
  A();
  A(const A &);
  A(A &&);
  ~A();
  int V[4];
};
int c();
#ifdef PRAGMA
#pragma optimize("g", on)
#endif

// CHECK-LABEL: define {{.*}} @"?one@@YA?AUA@@XZ"
// CHECK-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// CHECK: ret void
A one() {
  A a;
  if (c())
    return a;
  while (c())
    if (c())
      return a;
  return a;
}

// CHECK-LABEL: define {{.*}} @"?inTry@@YA?AUA@@XZ"
// CHECK-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// CHECK: ret void
A inTry() {
  A a;
  try {
    if (c())
      return a;
  } catch (int) {
    return a;
  }
  return a;
}

// CHECK-LABEL: define {{.*}} @"?loopAndTemporary@@YA?AUA@@XZ"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
A loopAndTemporary() {
  for (int i = 0; i < 3; ++i) {
    A a;
    if (c())
      return a;
  }
  return A();
}

// CHECK-LABEL: define {{.*}} @"?deadTemporary@@YA?AUA@@XZ"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
A deadTemporary() {
  A a;
  if (0)
    return A();
  return a;
}

// CHECK-LABEL: define {{.*}} @"?branches@@YA?AUA@@XZ"
// CHECK-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// CHECK: ret void
A branches() {
  if (c()) {
    A a;
    return a;
  } else {
    A b;
    return b;
  }
}

// CHECK-LABEL: define {{.*}} @"?reaching@@YA?AUA@@XZ"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
A reaching() {
  if (c()) {
    A a;
    if (c())
      return a;
  }
  A b;
  return b;
}

// CHECK-LABEL: define {{.*}} @"?branchesAndTry@@YA?AUA@@XZ"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
A branchesAndTry() {
  try {
    c();
  } catch (int) {
  }
  if (c()) {
    A a;
    return a;
  } else {
    A b;
    return b;
  }
}

// 'return {a};' is 'return a;', with a move and no elision from C++23 on.
// CHECK-LABEL: define {{.*}} @"?braced@@YA?AUA@@XZ"
// BRACE-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// BRACE23: invoke {{.*}} @"??0A@@QEAA@$$QEAU0@@Z"
// CHECK: ret void
A braced() {
  A a;
  return {a};
}

// CHECK-LABEL: define {{.*}} @"??$deduced@H@@YA?A{{.*}}XZ"
// CHECK-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// CHECK: ret void
template <class T> auto deduced() {
  A a;
  return a;
}

// CHECK-LABEL: define {{.*}} @"??$discarded@H@@YA?AUA@@XZ"
// CHECK-NOT: (call|invoke) {{.*}} @"??0A@@QEAA@{{[$A]}}{{.*}}U0@@Z"
// CHECK: ret void
template <class T> A discarded() {
  A a;
  if constexpr (sizeof(T) == 1)
    return A();
  return a;
}
template auto deduced<int>();
template A discarded<int>();
