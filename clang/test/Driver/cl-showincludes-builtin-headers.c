// openrt F235: a header of the compiler's resource directory is listed once in
// /showIncludes and /sourceDependencies, however often it is included. cl has
// one header per name and lists yvals_core.h, vadefs.h, intrin.h, stddef.h, ...
// once (14.51, measured: each included twice). Ours are two files, the wrapper
// in the resource directory and the toolset's header behind its #include_next;
// both are read, so both are listed.
// Other headers follow cl's rule (measured): listed again when read again (no
// guard, or a guard that does not cover the whole file), once with a guard
// around the whole file or #pragma once.

// RUN: rm -rf %t && split-file %s %t

// The real wrappers. -H (GNU style) lists every entry of a file: the guard of a
// wrapper covers the whole file, so it is not read a second time.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X /imsvc %t/vc \
// RUN:   /Zs /showIncludes /sourceDependencies %t/wrap.json /clang:-MD /clang:-MF%t/wrap.d -- %t/wrap.c > %t/wrap.txt 2>&1
// RUN: FileCheck %s --check-prefix=WRAP --input-file=%t/wrap.txt
// WRAP:      Note: including file: {{.*}}one.h
// WRAP-NEXT: Note: including file:  {{.*}}include\yvals_core.h
// WRAP-NEXT: Note: including file:   {{.*}}vc\yvals_core.h
// WRAP-NEXT: Note: including file:  {{.*}}include\vadefs.h
// WRAP-NEXT: Note: including file:   {{.*}}vc\vadefs.h
// WRAP-NEXT: Note: including file: {{.*}}two.h
// WRAP-NOT:  Note: including file
// RUN: FileCheck %s --check-prefix=WRAP-JSON --input-file=%t/wrap.json
// WRAP-JSON:      "Includes": [
// WRAP-JSON-NEXT:   "{{.*}}one.h",
// WRAP-JSON-NEXT:   "{{.*}}include\\yvals_core.h",
// WRAP-JSON-NEXT:   "{{.*}}vc\\yvals_core.h",
// WRAP-JSON-NEXT:   "{{.*}}include\\vadefs.h",
// WRAP-JSON-NEXT:   "{{.*}}vc\\vadefs.h",
// WRAP-JSON-NEXT:   "{{.*}}two.h"
// WRAP-JSON-NEXT: ]
// RUN: FileCheck %s --check-prefix=WRAP-MD --input-file=%t/wrap.d
// WRAP-MD-DAG: include{{[/\\]+}}yvals_core.h
// WRAP-MD-DAG: vc{{[/\\]+}}yvals_core.h
// WRAP-MD-DAG: include{{[/\\]+}}vadefs.h
// WRAP-MD-DAG: vc{{[/\\]+}}vadefs.h
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X /imsvc %t/vc \
// RUN:   /Zs /clang:-H /clang:-sys-header-deps -- %t/wrap.c 2>&1 | FileCheck %s --check-prefix=ENTER
// ENTER:      {{^}}. {{.*}}one.h
// ENTER-NEXT: {{^}}.. {{.*}}include{{[/\\]+}}yvals_core.h
// ENTER-NEXT: {{^}}... {{.*}}vc{{[/\\]+}}yvals_core.h
// ENTER-NEXT: {{^}}.. {{.*}}include{{[/\\]+}}vadefs.h
// ENTER-NEXT: {{^}}... {{.*}}vc{{[/\\]+}}vadefs.h
// ENTER-NEXT: {{^}}. {{.*}}two.h
// ENTER-NOT:  {{^}}.

// The arm64 and intrinsic wrappers have the same guard.
// RUN: %clang --target=aarch64-pc-windows-msvc -fms-extensions -fms-compatibility-version=19.51 -ffreestanding -fsyntax-only -H -Xclang -sys-header-deps \
// RUN:   %t/arm64.c 2>&1 | FileCheck %s --check-prefix=ONCE \
// RUN:   --implicit-check-not=intrin0.h --implicit-check-not=arm64intr.h
// ONCE: {{^}}. {{.*}}intrin0.h
// ONCE: {{^}}. {{.*}}arm64intr.h

// A resource directory header that is read again by design, as stddef.h: listed
// the first time only. What the second reading adds (part2.h) is listed. The
// same shape outside the resource directory (user.h) is listed each time.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X -resource-dir %t/res /I%t/inc \
// RUN:   /Zs /showIncludes /sourceDependencies %t/again.json -- %t/again.c > %t/again.txt 2>&1
// RUN: FileCheck %s --check-prefix=AGAIN --input-file=%t/again.txt
// AGAIN:      Note: including file: {{.*}}res{{.*}}include\again.h
// AGAIN-NEXT: Note: including file:  {{.*}}part1.h
// AGAIN-NEXT: Note: including file:  {{.*}}part2.h
// AGAIN-NEXT: Note: including file: {{.*}}inc\user.h
// AGAIN-NEXT: Note: including file: {{.*}}inc\user.h
// AGAIN-NEXT: Note: including file: {{.*}}inc\guard.h
// AGAIN-NEXT: Note: including file: {{.*}}inc\once.h
// AGAIN-NOT:  Note: including file
// RUN: FileCheck %s --check-prefix=AGAIN-JSON --input-file=%t/again.json
// AGAIN-JSON:      "Includes": [
// AGAIN-JSON-NEXT:   "{{.*}}include\\again.h",
// AGAIN-JSON-NEXT:   "{{.*}}part1.h",
// AGAIN-JSON-NEXT:   "{{.*}}part2.h",
// AGAIN-JSON-NEXT:   "{{.*}}inc\\user.h",
// AGAIN-JSON-NEXT:   "{{.*}}inc\\user.h",
// AGAIN-JSON-NEXT:   "{{.*}}inc\\guard.h",
// AGAIN-JSON-NEXT:   "{{.*}}inc\\once.h"
// AGAIN-JSON-NEXT: ]

//--- vc/yvals_core.h
#pragma once
//--- vc/vadefs.h
#pragma once
//--- one.h
#include <yvals_core.h>
#include <vadefs.h>
//--- two.h
#include <yvals_core.h>
#include <vadefs.h>
//--- wrap.c
#include "one.h"
#include "two.h"
//--- arm64.c
#include <intrin0.h>
#include <intrin0.h>
#include <arm64intr.h>
#include <arm64intr.h>
//--- res/include/again.h
#ifndef AGAIN_H
#define AGAIN_H
#include <part1.h>
#else
#include <part2.h>
#endif
//--- res/include/part1.h
int part1;
//--- res/include/part2.h
#ifndef PART2_H
#define PART2_H
int part2;
#endif
//--- inc/user.h
extern int user;
//--- inc/guard.h
#ifndef GUARD_H
#define GUARD_H
int guard;
#endif
//--- inc/once.h
#pragma once
int once;
//--- again.c
#include <again.h>
#include <again.h>
#include <again.h>
#include <user.h>
#include <user.h>
#include <guard.h>
#include <guard.h>
#include <once.h>
#include <once.h>
