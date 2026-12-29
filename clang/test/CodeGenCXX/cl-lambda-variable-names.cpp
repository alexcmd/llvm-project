// cl names a lambda in the initializer of a namespace-scope variable after the
// variable only if that has external linkage and is declared with 'auto'. The
// other lambdas are <lambda_N> with the count of the translation unit, and local
// to it, as are the templates instantiated on them. With the legacy lambda
// processor (/Zc:lambda-) all of them are local; cl's names contain a hash of
// the path of the source file there, and Clang numbers the lambdas instead.
// Measured with cl 14.51.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++20 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 /permissive- -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 -Xclang -emit-llvm /c /clang:-o- -- %s | FileCheck --check-prefixes=CHECK,HASH %s

int ex(int);
template <class F> int call(F f) { return f(); }
template <class F> auto deduced(F f) { return f(); }

// Outside a comdat: the closure of 'inline auto' is shared by the program.
// CHECK-DAG: @"?ordinary@@3HA" = dso_local global
// NUM-DAG: @"?shared@@3V<lambda>@shared@@A" = linkonce_odr
// HASH-DAG: @"?shared@@3V<lambda>@@A" = linkonce_odr
// HASH-DAG: @"?shared@N@@3V<lambda>@@A" = linkonce_odr

int ordinary = [] { return ex(1); }();
// CHECK-DAG: define internal {{.*}} @"??R<lambda_1>@@QEBA@XZ"
int argument = call([] { return ex(2); });
// CHECK-DAG: define internal {{.*}} @"??R<lambda_2>@@QEBA@XZ"
// CHECK-DAG: define internal {{.*}} @"??$call@V<lambda_2>@@@@YAHV<lambda_2>@@@Z"
namespace N {
int inNamespace = [] { return ex(3); }();
}
// CHECK-DAG: define internal {{.*}} @"??R<lambda_3>@N@@QEBA@XZ"
static auto internal = [] { return ex(4); };
// CHECK-DAG: define internal {{.*}} @"??R<lambda_4>@@QEBA@XZ"
constexpr auto constant = [] { return ex(5); };
// CHECK-DAG: define internal {{.*}} @"??R<lambda_5>@@QEBA@XZ"
decltype(auto) decltyped = [] { return ex(6); };
// CHECK-DAG: define internal {{.*}} @"??R<lambda_6>@@QEBA@XZ"
template <class T> int variableTemplate = [] { return ex(sizeof(T)); }();
// NUM-DAG: define internal {{.*}} @"??R<lambda_8>@@QEBA@XZ"
// HASH-DAG: define internal {{.*}} @"??R<lambda_{{[0-9]+}}>@@QEBA@XZ"

inline auto shared = [] { return ex(7); };
// NUM-DAG: define linkonce_odr {{.*}} @"??R<lambda>@shared@@QEBA@XZ"
namespace N {
inline auto shared = [] { return ex(8); };
}
// NUM-DAG: define linkonce_odr {{.*}} @"??R<lambda>@shared@N@@QEBA@XZ"

// Instantiated while the initializer is parsed: the name still depends on the
// number of lambdas in the whole initializer.
auto one = deduced([] { return ex(9); });
// NUM-DAG: define linkonce_odr {{.*}} @"??$deduced@V<lambda>@one@@@@YA?A{{.*}}V<lambda>@one@@@Z"
auto two = deduced([] { return ex(10); }) + deduced([] { return ex(11); });
// NUM-DAG: define linkonce_odr {{.*}} @"??$deduced@V<lambda1>@two@@@@YA?A{{.*}}V<lambda1>@two@@@Z"
// NUM-DAG: define linkonce_odr {{.*}} @"??$deduced@V<lambda2>@two@@@@YA?A{{.*}}V<lambda2>@two@@@Z"

struct S { int m = [] { return ex(12); }(); };
// NUM-DAG: define linkonce_odr {{.*}} @"??R<lambda_7_>@S@@QEBA@XZ"
int use() {
  return internal() + constant() + decltyped() + shared() + N::shared() +
         variableTemplate<int> + S().m;
}
