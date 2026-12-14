// F156: /W1 and /W2 must keep their level when a config file is in use
// (the level was read by argument index, which is wrong for the merged list).

// RUN: rm -rf %t && mkdir %t
// RUN: echo "-DFROM_CFG" > %t/cl.cfg
// RUN: %clang_cl --config=%t/cl.cfg --target=x86_64-pc-windows-msvc /c -### /W1 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W1 %s
// RUN: %clang_cl --config=%t/cl.cfg --target=x86_64-pc-windows-msvc /c -### /W2 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W2 %s
// RUN: %clang_cl --config=%t/cl.cfg --target=x86_64-pc-windows-msvc /c -### /W3 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W3 %s
// RUN: %clang_cl --no-default-config --target=x86_64-pc-windows-msvc /c -### /W1 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=W1 %s

// W1-DAG: "-D_MSVC_WARNING_LEVEL=1L"
// W1-DAG: "-Wno-deprecated-declarations"
// W2: "-D_MSVC_WARNING_LEVEL=2L"
// W3: "-D_MSVC_WARNING_LEVEL=3L"
