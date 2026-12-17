// cl 19.51 instantiates the default argument of a templated function at each
// use, so each call has its own lambda and its own statics of that lambda
// (run time: k(0), k(0) give 10 and 10; a function that is not templated gives
// 10 and 11).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -emit-llvm %s -o - | FileCheck %s --check-prefix=ITANIUM

template <class T>
int k(T t, int (*fn)(T) = [](T x) { static int s = 10; return x + s++; }) {
  return fn(t);
}
inline int plain(int t, int (*fn)(int) = [](int x) { static int s = 20; return x + s++; }) {
  return fn(t);
}
// A generic lambda that uses the default argument it is in: the use in its
// body does not create another lambda (cl: template instantiation depth).
struct R {
  template <class T>
  static int rec(T t, int (*fn)(T) = [](auto x) -> int { return x ? R::rec<int>(x - 1) : 0; }) {
    return fn(t);
  }
};

int use() { return k(0) + k(0) + plain(0) + plain(0); }
int use_rec() { return R::rec(1) + R::rec(2); }

// CHECK-DAG: @"?s@?1???R<lambda_2_>@@QEBA@H@Z@4HA" = internal global i32 10
// CHECK-DAG: @"?s@?1???R<lambda_3_>@@QEBA@H@Z@4HA" = internal global i32 10
// CHECK-DAG: @"?s@?1???R<lambda_1_>@@QEBA@H@Z@4HA" = internal global i32 20
// CHECK-NOT: = internal global i32 20

// ITANIUM: global i32 10
// ITANIUM-NOT: global i32 10
