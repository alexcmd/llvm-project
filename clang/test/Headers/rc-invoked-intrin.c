// openrt RC-RESOURCE-DIR: llvm-rc reads intrin.h and intrin0.h from the
// resource directory of an openrt root, with RC_INVOKED and no _MSC_VER; it has
// no #include_next, and there is nothing in them for it.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -E -DRC_INVOKED %s | FileCheck %s
// RUN: not %clang_cc1 -triple x86_64-pc-windows-msvc -E %s 2>&1 | FileCheck %s --check-prefix=NEXT
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-compatibility-version=19 -ffreestanding -E -DRC_INVOKED %s | FileCheck %s --check-prefix=MSC

#include <intrin.h>
#include <intrin0.h>
// CHECK-NOT: include_next
// CHECK-NOT: __INTRIN_H
// CHECK: rc_ok
// NEXT: 'intrin.h' file not found
// MSC: rc_ok
#ifdef __INTRIN_H
rc_ok
#elif !defined(_MSC_VER)
rc_ok
#endif
