// CL-NOEXCEPT-TYPES: the two macros cl 14.51 defines while noexcept is part of
// the function type.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 /E /clang:-dM -- %s | FileCheck --check-prefix=ON %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 /Zc:noexceptTypes- /Zc:noexceptTypes /E /clang:-dM -- %s | FileCheck --check-prefix=ON %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++17 /Zc:noexceptTypes- /E /clang:-dM -- %s | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++latest /Zc:noexceptTypes- /E /clang:-dM -- %s | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /std:c++14 /Zc:noexceptTypes /E /clang:-dM -- %s | FileCheck --check-prefix=OFF %s
// ON-DAG: #define _NOEXCEPT_TYPES_SUPPORTED 1
// ON-DAG: #define __cpp_noexcept_function_type 201510L
// OFF-NOT: #define {{_NOEXCEPT_TYPES_SUPPORTED|__cpp_noexcept_function_type}}
