// CL-NOEXCEPT-TYPES: the last of /Zc:noexceptTypes and /Zc:noexceptTypes- wins.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++17 /Zc:noexceptTypes- -### -- %s 2>&1 | FileCheck --check-prefix=OFF --implicit-check-not='argument unused' %s
// OFF: "-fms-no-noexcept-types"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++17 /Zc:noexceptTypes- /Zc:noexceptTypes -### -- %s 2>&1 | FileCheck --check-prefix=ON --implicit-check-not='argument unused' %s
// ON: D9025 : overriding '/Zc:noexceptTypes-' with '/Zc:noexceptTypes'
// ON-NOT: "-fms-no-noexcept-types"
