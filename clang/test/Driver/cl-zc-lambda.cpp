// cl names lambdas after a hash unless /Zc:lambda, /permissive- or /std:c++20
// and later selects its conforming lambda processor; the last of these and
// /Zc:lambda- wins, and /permissive takes a /permissive- back (observed with
// cl 19.51).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++17 -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:lambda /Zc:lambda- -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++20 /Zc:lambda- -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /permissive- /Zc:lambda- -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /permissive- /permissive -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++20 /Zc:lambda- /permissive- /permissive -### -- %s 2>&1 | FileCheck --check-prefix=HASH %s
// HASH-NOT: argument unused
// HASH: "-fms-hashed-lambda-names"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++20 -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++latest -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:lambda -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /permissive- -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:lambda- /permissive- -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:lambda- /std:c++20 -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:lambda /permissive -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /std:c++20 /permissive -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TC -### -- %s 2>&1 | FileCheck --check-prefix=NUM %s
// NUM-NOT: argument unused
// NUM-NOT: "-fms-hashed-lambda-names"

int i;
