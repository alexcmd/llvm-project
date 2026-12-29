// openrt CL-IDENTITY: cl defines none of the clang identity macros;
// clang-cl leaves them out unless /clang:-fms-clang-identity; the clang driver
// keeps them. Without them, as cl 14.51, clang-cl predefines _MSVC_WARNING_LEVEL (the final /W level:
// 0 for /W0 and /w, 100 for /Wall, 1 by default; a long, 1L, only with its
// conforming preprocessor), _MSVC_MT for /MT only and _MSVC_MD for /MD only.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=NOID,W1,MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /clang:-fms-clang-identity -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ID %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -fno-ms-clang-identity -fms-clang-identity -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ID %s
// RUN: %clang --target=x86_64-pc-windows-msvc -c -### %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ID %s
// RUN: %clang --target=x86_64-pc-windows-msvc -c -### -fno-ms-clang-identity %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOIDGNU %s

// NOID-DAG: "-fno-ms-clang-identity"
// ID-NOT: "-fno-ms-clang-identity"
// ID-NOT: "-D_MSVC_WARNING_LEVEL
// ID-NOT: "-D_MSVC_MT
// NOIDGNU: "-fno-ms-clang-identity"
// W1-DAG: "-D_MSVC_WARNING_LEVEL=1"
// MT-DAG: "-D_MSVC_MT=1"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /W4 /MD -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=W4,NOMT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /W2 /W4 /MTd -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=W4,NOMT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /W3 /MDd -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=W3,NOMT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /Wall -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=WALL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /W0 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W0 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /W4 /w -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W0 %s
// W4: "-D_MSVC_WARNING_LEVEL=4"
// W3: "-D_MSVC_WARNING_LEVEL=3"
// WALL: "-D_MSVC_WARNING_LEVEL=100"
// W0: "-D_MSVC_WARNING_LEVEL=0"
// NOMT-NOT: "-D_MSVC_MT
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /MD -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=MD %s
// MD: "-D_MSVC_MD=1"

// The conforming preprocessor (/Zc:preprocessor, or C from /std:c11 on) adds
// the suffix and sets _MSVC_TRADITIONAL to 0.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /TP /Zc:preprocessor -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=CONF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /TC /std:c11 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=CONF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /TC /std:clatest -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=CONF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /TC /std:c17 /Zc:preprocessor- -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=TRAD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /TP /std:c++20 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=TRAD %s
// CONF-DAG: "-D_MSVC_WARNING_LEVEL=1L"
// CONF-DAG: "-D_MSVC_TRADITIONAL=0"
// TRAD-NOT: "-D_MSVC_TRADITIONAL
// TRAD: "-D_MSVC_WARNING_LEVEL=1"
// TRAD-NOT: "-D_MSVC_TRADITIONAL
