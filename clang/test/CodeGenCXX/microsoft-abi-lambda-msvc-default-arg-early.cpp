// A default argument lambda of a namespace-scope function whose closure type
// is mangled before the function declarator is complete: the conversion of
// the lambda to the parameter type instantiates a variable template on the
// closure, and the instantiated variable goes to the mangler at once. The
// parameter still belongs to the translation unit then; the mangler crashed
// looking for the context of its function (UE 5.8: TFunctionRef<void(int)> F
// = [](int) {} with std::decay / std::is_function_v on the closure).
// Names as cl 19.44 and 19.51 (x64): ??R<lambda_1_>@N@@QEBA@XZ,
// ??R<lambda_2_>@@QEBA@XZ, ?s@?1???R<lambda_1_>@N@@QEBA@XZ@4HA.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fclang-abi-compat=23 -emit-llvm %s -o /dev/null

template <class T> constexpr bool V = false;
template <class T> struct U { static constexpr bool b = V<T>; };
struct R { template <class F, bool = U<F>::b> R(F f) { f(); } };
int mk();
namespace N {
void W(R h = [] { static int s = mk(); }) {}
void use() { W(); }
}
void G(R h = [] { mk(); }) {}
void useG() { G(); }
// A block-scope declaration: the closure is created in the body of L.
void L() { void B(R h = [] { mk(); mk(); }); }

// CHECK-DAG: @"?s@?1???R<lambda_1_>@N@@QEBA@XZ@4HA" = internal global i32 0
// CHECK-DAG: define internal {{.*}} @"??R<lambda_1_>@N@@QEBA@XZ"(
// CHECK-DAG: define internal {{.*}} @"??R<lambda_2_>@@QEBA@XZ"(
