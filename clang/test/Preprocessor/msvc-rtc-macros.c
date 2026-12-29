// CL-RTC: the macros of cl /RTC (observed, cl 14.51).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-runtime-checks=1 -E -dM %s | FileCheck --check-prefixes=RTC,NOCONV %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-runtime-checks=3 -E -dM %s | FileCheck --check-prefixes=RTC,NOCONV %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-runtime-checks=4 -E -dM %s | FileCheck --check-prefixes=RTC,CONV %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -E -dM %s | FileCheck --check-prefix=NONE %s
// CL-RTC: cl 14.51 defines them alike on x86 and ARM64, where this build runs no check yet.
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-runtime-checks=4 -E -dM %s | FileCheck --check-prefixes=RTC,CONV %s
// RUN: %clang_cc1 -triple aarch64-pc-windows-msvc -fms-runtime-checks=4 -E -dM %s | FileCheck --check-prefixes=RTC,CONV %s
// CONV-DAG: #define _RTC_CONVERSION_CHECKS_ENABLED 1
// NOCONV-NOT: _RTC_CONVERSION_CHECKS_ENABLED
// RTC-DAG: #define __MSVC_RUNTIME_CHECKS 1
// NOCONV-NOT: _RTC_CONVERSION_CHECKS_ENABLED
// NONE-NOT: __MSVC_RUNTIME_CHECKS
// NONE-NOT: _RTC_CONVERSION_CHECKS_ENABLED
