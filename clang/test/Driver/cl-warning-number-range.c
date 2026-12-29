// openrt CL-WARNING-NUMBER-RANGE: cl 14.51 takes warning numbers 4000..5999
// for /we /wd /wo /w<l>; any other is D9014 (a warning) and stands for 5999.
// The numbers of code analysis, 6001..6999 and 20001..39999, are valid for
// /we /wd /wo, with or without /analyze; /w<l> does not take them (D9043).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /we9999 /wd3999 /w19999 /wo6000 -- %s 2>&1 | FileCheck %s
// CHECK: warning D9014 : invalid value '9999' for '/we'; assuming '5999'
// CHECK: warning D9014 : invalid value '3999' for '/wd'; assuming '5999'
// CHECK: warning D9014 : invalid value '9999' for '/w1'; assuming '5999'
// CHECK: warning D9014 : invalid value '6000' for '/wo'; assuming '5999'
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /we5999 /wd4000 -- %s 2>&1 | FileCheck --check-prefix=OK %s
// OK-NOT: D9014
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /wd6001 /we6011 /wo6999 /wd20001 /wd26000 /wd28183 /we39999 -- %s 2>&1 | FileCheck --check-prefix=ANALYSIS %s
// ANALYSIS-NOT: warning D
// ANALYSIS: "-Wno-cl-analysis-6001"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /wd6000 /wd7000 /wd20000 /wd40000 /w16011 -- %s 2>&1 | FileCheck --check-prefix=OUTSIDE %s
// OUTSIDE-DAG: warning D9014 : invalid value '6000' for '/wd'; assuming '5999'
// OUTSIDE-DAG: warning D9014 : invalid value '7000' for '/wd'; assuming '5999'
// OUTSIDE-DAG: warning D9014 : invalid value '20000' for '/wd'; assuming '5999'
// OUTSIDE-DAG: warning D9014 : invalid value '40000' for '/wd'; assuming '5999'
// OUTSIDE-DAG: warning D9043 : invalid value '6011' for '/w1'; assuming '5999'
