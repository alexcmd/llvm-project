// The scope of a type in an extern "C" function has the type of the function,
// that of a variable has none: MSVC links the member functions of the local
// classes of an inline one by these names (measured, cl 14.51).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck %s

int ex(int);
extern "C" inline int shared(int p) {
  struct Local {
    int m() { static int k = ex(1); return k; }
  };
  static int v = ex(2);
  return Local().m() + v + [] { return ex(3); }();
}
// CHECK-DAG: @"?v@?1??shared@@9@4HA" = linkonce_odr
// CHECK-DAG: @"?k@?1??m@Local@?1??shared@@YAHH@Z@QEAAHXZ@4HA" = linkonce_odr
// CHECK-DAG: define linkonce_odr {{.*}} @"?m@Local@?1??shared@@YAHH@Z@QEAAHXZ"
// CHECK-DAG: define linkonce_odr {{.*}} @"??R<lambda_1>@?1??shared@@YAHH@Z@QEBA@XZ"

int main() {
  enum E { A };
  static E e;
  static auto l = [] { return ex(4); };
  return shared(1) + e + l();
}
// CHECK-DAG: @"?e@?1??main@@9@4W4E@?1??1@YAHXZ@A" = internal
// CHECK-DAG: @"?l@?1??main@@9@4V<lambda>@?1??1@YAHXZ@A" = internal
// CHECK-DAG: define internal {{.*}} @"??R<lambda_1>@?1??main@@YAHXZ@QEBA@XZ"
