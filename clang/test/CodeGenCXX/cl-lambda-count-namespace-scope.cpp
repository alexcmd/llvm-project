// The count behind <lambda_N_>, the name of a lambda in a default member
// initializer, includes the lambdas at namespace scope, but not those in the
// initializer of a variable declared with a placeholder type, nor those in a
// lambda body. The names are visible to the linker (measured with cl 14.51).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck %s

int ex();
int immediate = [] { return 1; }();
struct S2 { int a = [] { return ex(); }(); };
auto named = [] { return 1; };
auto condition = true ? [] { return 1; }() : 2;
struct S3 { int a = [] { return ex(); }(); };
int two = [] { return 1; }() + [x = [] { return 2; }()] { return x; }();
int body = [] { return [] { return 1; }(); }();
struct S8 { int a = [] { return ex(); }(); };
static_assert([] { return true; }());
struct S10 { int a = [] { return ex(); }(); };
int use() { return S2().a + S3().a + S8().a + S10().a; }

// CHECK-DAG: define linkonce_odr {{.*}}@"??R<lambda_2_>@S2@@QEBA@XZ"
// CHECK-DAG: define linkonce_odr {{.*}}@"??R<lambda_3_>@S3@@QEBA@XZ"
// CHECK-DAG: define linkonce_odr {{.*}}@"??R<lambda_8_>@S8@@QEBA@XZ"
// CHECK-DAG: define linkonce_odr {{.*}}@"??R<lambda_10_>@S10@@QEBA@XZ"
