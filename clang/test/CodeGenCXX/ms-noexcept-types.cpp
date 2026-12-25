// CL-NOEXCEPT-TYPES: /Zc:noexceptTypes- is visible in the names.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fms-compatibility-version=19.51 -std=c++17 -emit-llvm -o - %s | FileCheck --check-prefix=ON %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fms-compatibility-version=19.51 -std=c++17 -fms-no-noexcept-types \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefix=OFF %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fms-compatibility-version=19.51 -std=c++14 -emit-llvm -o - %s | FileCheck --check-prefix=OFF %s

// ON: @"?p@@3P6AXX_EEA"
// OFF: @"?p@@3P6AXXZEA"
void (*p)() noexcept;
// ON: define {{.*}}@"?g@@YAXP6AXX_E@Z"
// OFF: define {{.*}}@"?g@@YAXP6AXXZ@Z"
void g(void (*)() noexcept) {}
template <class T> void h(T) {}
// ON: define {{.*}}@"??$h@P6AXX_E@@YAXP6AXX_E@Z"
// OFF: define {{.*}}@"??$h@P6AXXZ@@YAXP6AXXZ@Z"
template void h(void (*)() noexcept);
