// openrt RC-RESOURCE-DIR: llvm-rc reads intrin.h and intrin0.h from the
// resource directory of an openrt root, with RC_INVOKED and no _MSC_VER; it has
// no #include_next, and there is nothing in them for it.
// (llvm-rc defines no __clang__.)
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -E -DRC_INVOKED -U__clang__ %s | FileCheck %s
// clang for MinGW with RC_INVOKED, as for windres, still goes on to the next
// intrin.h and intrin0.h.
// RUN: rm -rf %t && mkdir -p %t
// RUN: echo '#define MINGW_INTRIN' > %t/intrin.h
// RUN: echo '#define MINGW_INTRIN0' > %t/intrin0.h
// RUN: %clang_cc1 -triple x86_64-w64-mingw32 -E -DRC_INVOKED -internal-isystem %t %s | FileCheck %s --check-prefix=MINGW
// RUN: %clang_cc1 -triple x86_64-pc-windows-gnu -E -DRC_INVOKED -internal-isystem %t %s | FileCheck %s --check-prefix=MINGW
// RUN: not %clang_cc1 -triple x86_64-pc-windows-msvc -E %s 2>&1 | FileCheck %s --check-prefix=NEXT
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-compatibility-version=19 -ffreestanding -E -DRC_INVOKED %s | FileCheck %s --check-prefix=MSC

#include <intrin.h>
#include <intrin0.h>
// CHECK-NOT: include_next
// CHECK-NOT: __INTRIN_H
// CHECK: rc_ok
// NEXT: 'intrin.h' file not found
// MSC: rc_ok
// MINGW: mingw_intrin mingw_intrin0
#if defined(MINGW_INTRIN) && defined(MINGW_INTRIN0)
mingw_intrin mingw_intrin0
#endif
#ifdef __INTRIN_H
rc_ok
#elif !defined(_MSC_VER)
rc_ok
#endif
