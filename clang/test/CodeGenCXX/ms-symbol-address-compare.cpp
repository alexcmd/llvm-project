// cl 14.51 (observed) compares the addresses of two symbols when the program
// runs, at /Od too: /alternatename and the linker's folding of identical
// functions can make them equal. Constant expressions see them as different.
// RUN: %clang_cc1 -std=c++20 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -triple x86_64-pc-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=OTHER
// RUN: %clang_cc1 -std=c++20 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -DCONSTINIT -verify %s

extern "C" {
int opt(void);
int opt_def(void) { return 7; }
extern int data;
int data_def = 1;
static int priv;
}
struct S {
  void f();
  void g();
};
constexpr bool same() { return opt == opt_def; }

static_assert(opt != opt_def);
static_assert(!same());
template <bool B> struct Q { static constexpr int V = B; };
static_assert(Q<opt == opt_def>::V == 0);

#ifdef CONSTINIT
constinit bool ci = opt == opt_def; // expected-error {{variable does not have a constant initializer}} \
  // expected-note {{required by 'constinit' specifier here}} \
  // expected-note {{comparison between pointers to unrelated objects}}
#else

// Dynamic, except where the variable can be used in a constant expression or
// the comparison is in a constexpr function.
// CHECK-DAG: @"?dyn@@3_NA" = dso_local global i8 0
// CHECK-DAG: @"?viafn@@3_NA" = dso_local global i8 0
// CHECK-DAG: @"?nul@@3_NA" = dso_local global i8 1
// CHECK-DAG: @"?loc@@3_NA" = dso_local global i8 1
// CHECK-NOT: global_var_init
// CHECK: define internal void @"??__Edyn@@YAXXZ"()
// CHECK: icmp eq ptr @opt, @opt_def
// CHECK-NOT: ??__E
// OTHER-NOT: __cxx_global_var_init
bool dyn = opt == opt_def;
bool viafn = same();
bool nul = opt != nullptr;
bool loc = &priv != &data;
const bool cst = opt == opt_def;

// CHECK-LABEL: define dso_local noundef i32 @"?branch@@YAHXZ"()
// CHECK: icmp eq ptr @opt, @opt_def
// CHECK: br i1
// OTHER-LABEL: define dso_local noundef i32 @_Z6branchv()
// OTHER-NOT: icmp
int branch() {
  if (opt == opt_def)
    return 1;
  return 2;
}

// CHECK-LABEL: define dso_local noundef zeroext i1 @"?vars@@YA_NXZ"()
// CHECK: icmp ne ptr @data, @data_def
// OTHER-LABEL: define dso_local noundef zeroext i1 @_Z4varsv()
// OTHER-NOT: icmp
bool vars() { return &data != &data_def; }

// CHECK-LABEL: define dso_local noundef zeroext i1 @"?call@@YA_NXZ"()
// CHECK: call noundef zeroext i1 @"?same@@YA_NXZ"()
bool call() { return same(); }

// CHECK-LABEL: define dso_local noundef zeroext i1 @"?members@@YA_NXZ"()
// CHECK: icmp eq ptr @"?f@S@@QEAAXXZ", @"?g@S@@QEAAXXZ"
bool members() { return &S::f == &S::g; }

// CHECK-LABEL: define dso_local noundef i32 @"?folded@@YAHXZ"()
// CHECK-NOT: icmp
// CHECK: ret i32
int folded() {
  return (cst ? 1 : 2) + (opt == opt ? 4 : 8) + (&priv == &data ? 16 : 32);
}
#endif
