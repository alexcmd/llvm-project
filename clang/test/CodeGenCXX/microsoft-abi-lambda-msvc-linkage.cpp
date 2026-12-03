// Linkage of lambdas as MSVC gives it (observed with cl 19.44, x64): a lambda
// in a default argument or in the initializer of a static data member is a
// local symbol (its call operator, its statics, a static data member of its
// closure type, a function taking its closure type); lambdas of default member
// initializers and of inline variables are external.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s --check-prefix=NOTAKE
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fclang-abi-compat=23 -emit-llvm %s -o - | FileCheck %s --check-prefix=C23

int mk(int);
struct A1 {
  static constexpr auto s = [] { static int v = mk(1); return v; };
  int m = [] { static int w = mk(2); return w; }();
};
inline int da(int x = [] { static int d = mk(3); return d; }()) { return x; }
struct B { int mb(int x = [] { static int e = mk(4); return e; }()) { return x; } };
inline auto iv = [] { static int g = mk(5); return g; };
template <class T> struct C { static constexpr auto t = [] { static int h = mk(6); return h; }; };
struct D { static int y; };
int D::y = [] { static int j = mk(8); return j; }();
template <class T> inline int ft(int a = [] { static int k = mk(9); return k; }()) { return a; }
// Not referenced, takes an internal type: cl does not emit it.
void take(decltype(A1::s) *) {}
void take2(decltype(A1::s) *) {}
int use() { A1 a; B b; take2(nullptr); return A1::s() + a.m + da() + b.mb() + iv() + C<int>::t() + D::y + ft<int>(); }

// CHECK-DAG: @"?v@?1???R<lambda_1>@A1@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?w@?1???R<lambda_2_>@A1@@QEBA@XZ@4HA" = linkonce_odr dso_local global
// CHECK-DAG: @"?d@?1???R<lambda_3_>@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?e@?1???R<lambda_4_>@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?g@?1???R<lambda>@iv@@QEBA@XZ@4HA" = linkonce_odr dso_local global
// CHECK-DAG: @"?h@?1???R<lambda_6>@?$C@H@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?j@?1???R<lambda_5>@D@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?k@?1???R<lambda_7_>@@QEBA@XZ@4HA" = internal global
// CHECK-DAG: @"?s@A1@@2V<lambda>@1@B" = internal
// CHECK-DAG: @"?t@?$C@H@@2V<lambda>@1@B" = internal
// CHECK-DAG: define internal {{.*}}@"??R<lambda_1>@A1@@QEBA@XZ"
// CHECK-DAG: define linkonce_odr {{.*}}@"??R<lambda_2_>@A1@@QEBA@XZ"
// CHECK-DAG: define internal {{.*}}@"??R<lambda_3_>@@QEBA@XZ"
// CHECK-DAG: define internal {{.*}}@"?take2@@YAXPEBV<lambda_1>@A1@@@Z"
// NOTAKE-NOT: @"?take@@

// C23-DAG: @"?v@?1???R<lambda_1>@s@A1@@QEBA?A?<auto>@@XZ@4HA" = linkonce_odr dso_local global
// C23-DAG: define dso_local void @"?take@@YAXPEBV<lambda_1>@s@A1@@@Z"
