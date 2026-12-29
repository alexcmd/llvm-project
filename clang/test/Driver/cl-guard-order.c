// CL-GUARD-ORDER: how /guard:cf, /guard:cf-, /guard:ehcont and /guard:ehcont-
// add up in cl 14.51, in the object and in the image.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf /guard:cf- -### -- %s 2>&1 | FileCheck --check-prefixes=CFOFF,NONE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:ehcont /guard:ehcont- -### -- %s 2>&1 | FileCheck --check-prefixes=EHOFF,NONE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:ehcont /guard:cf- -### -- %s 2>&1 | FileCheck --check-prefixes=EHCFOFF,NONE %s
// CFOFF: D9025 : overriding '/guard:cf' with '/guard:cf-'
// EHOFF: D9025 : overriding '/guard:ehcont' with '/guard:ehcont-'
// EHCFOFF: D9025 : overriding '/guard:ehcont' with '/guard:cf-'
// NONE: "-cc1"
// NONE-NOT: "-cfguard
// NONE-NOT: "-ehcontguard
// NONE-NOT: "-guard:

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf- /guard:cf -### -- %s 2>&1 | FileCheck --check-prefix=CFON %s
// CFON: D9025 : overriding '/guard:cf-' with '/guard:cf'
// CFON: "-cc1"
// CFON-NOT: "-ehcontguard"
// CFON-SAME: "-cfguard"
// CFON: "-guard:cf"
// CFON-NOT: "-guard:ehcont"

// /guard:ehcont- leaves /guard:cf in the object, but the image lost it with
// /guard:ehcont.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf /guard:ehcont /guard:ehcont- -### -- %s 2>&1 | FileCheck --check-prefixes=BOTHEH,OBJCF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf /guard:ehcont /guard:cf- -### -- %s 2>&1 | FileCheck --check-prefixes=BOTHCF,OBJCF %s
// BOTHEH: D9025 : overriding '/guard:ehcont' with '/guard:ehcont-'
// BOTHCF: D9025 : overriding '/guard:ehcont' with '/guard:cf-'
// OBJCF: "-cc1"
// OBJCF-NOT: "-ehcontguard"
// OBJCF-SAME: "-cfguard"
// OBJCF-NOT: "-guard:

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:ehcont /guard:cf /guard:cf- -### -- %s 2>&1 | FileCheck --check-prefix=OBJEH %s
// OBJEH: D9025 : overriding '/guard:cf' with '/guard:cf-'
// OBJEH: "-cc1"
// OBJEH-SAME: "-ehcontguard"
// OBJEH-NOT: "-cfguard"
// OBJEH: "-guard:cf" "-guard:ehcont"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf,nochecks /guard:cf- -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
