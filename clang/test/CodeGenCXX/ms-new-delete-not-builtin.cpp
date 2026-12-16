// openrt F179: cl never omits the replaceable global operator new/delete
// calls of a new-/delete-expression; in MSVC compatibility mode the calls are
// not 'builtin', so the optimizer cannot remove a new/delete pair (a replaced
// operator delete is reached when a constructor throws, as with cl).
// __builtin_operator_new/delete still allow elision.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s --check-prefixes=MS
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -emit-llvm -O2 -o - %s | FileCheck %s --check-prefixes=MSO2
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fcxx-exceptions -fexceptions -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s --check-prefixes=NOCOMPAT

typedef __SIZE_TYPE__ size_t;
namespace std { struct nothrow_t {}; extern const nothrow_t nothrow; }
void *operator new(size_t, const std::nothrow_t &) noexcept;
void operator delete(void *, const std::nothrow_t &) noexcept;

struct X { int v; X() { throw 1; } };

// MS-LABEL: define {{.*}}@"?nothrow_ctor_throws@@YAXXZ"
// MS: call {{.*}}@"??2@YAPEAX_KAEBUnothrow_t@std@@@Z"({{.*}}) #[[NOATTR:[0-9]+]]
// MS: call void @"??3@YAXPEAXAEBUnothrow_t@std@@@Z"({{.*}}) #[[NOATTR2:[0-9]+]] [ "funclet"
// NOCOMPAT-LABEL: define {{.*}}@"?nothrow_ctor_throws@@YAXXZ"
// NOCOMPAT: call {{.*}}@"??2@YAPEAX_KAEBUnothrow_t@std@@@Z"({{.*}}) #[[BNEW:[0-9]+]]
// MSO2-LABEL: define {{.*}}@"?nothrow_ctor_throws@@YAXXZ"
// MSO2: call {{.*}}@"??2@YAPEAX_KAEBUnothrow_t@std@@@Z"
// MSO2: call void @"??3@YAXPEAXAEBUnothrow_t@std@@@Z"
void nothrow_ctor_throws() { new (std::nothrow) X; }

// MS-LABEL: define {{.*}}@"?plain_ctor_throws@@YAXXZ"
// MS: {{call|invoke}} {{.*}}@"??2@YAPEAX_K@Z"(i64 {{.*}}4) #[[NOATTR3:[0-9]+]]
// MSO2-LABEL: define {{.*}}@"?plain_ctor_throws@@YAXXZ"
// MSO2: {{call|invoke}} {{.*}}@"??2@YAPEAX_K@Z"
// MSO2: call void @"??3@YAXPEAX
void plain_ctor_throws() { new X; }

// MSO2-LABEL: define {{.*}}@"?new_delete_pair@@YAXXZ"
// MSO2: call {{.*}}@"??2@YAPEAX_K@Z"
// MSO2: call void @"??3@YAXPEAX
void new_delete_pair() { int *p = new int(1); delete p; }

// MS-LABEL: define {{.*}}@"?explicit_builtin@@YAXXZ"
// MS: call {{.*}}@"??2@YAPEAX_K@Z"(i64 {{.*}}4) #[[BUILTIN_NEW:[0-9]+]]
// MSO2-LABEL: define {{.*}}@"?explicit_builtin@@YAXXZ"
// MSO2-NOT: call
// MSO2: ret void
void explicit_builtin() { __builtin_operator_delete(__builtin_operator_new(4)); }

// MS-DAG: attributes #[[NOATTR]] = { {{[^b]}}
// MS-DAG: attributes #[[NOATTR2]] = { {{[^b]}}
// MS-DAG: attributes #[[NOATTR3]] = { {{[^b]}}
// MS-DAG: attributes #[[BUILTIN_NEW]] = { builtin
// NOCOMPAT: attributes #[[BNEW]] = { builtin
