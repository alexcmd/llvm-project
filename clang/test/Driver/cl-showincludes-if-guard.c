// openrt F235: cl does not read a header again that has an #ifndef guard around
// the whole file or #pragma once. A guard written with #if, in any form, is
// none for it: it reads the header again, and /showIncludes and
// /sourceDependencies list it each time (cl 14.51, measured: every case here).
// Clang does not read it again, and lists it as cl does.

// RUN: rm -rf %t && split-file %s %t
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X \
// RUN:   /Zs /showIncludes /sourceDependencies %t/m.json /clang:-MD /clang:-MF%t/m.d -- %t/m.c > %t/m.txt 2>&1
// RUN: FileCheck %s --check-prefix=SHOW --input-file=%t/m.txt
// SHOW:      Note: including file: {{.*}}paren.h
// SHOW-NEXT: Note: including file: {{.*}}paren.h
// SHOW-NEXT: Note: including file: {{.*}}bare.h
// SHOW-NEXT: Note: including file: {{.*}}bare.h
// SHOW-NEXT: Note: including file: {{.*}}outer.h
// SHOW-NEXT: Note: including file: {{.*}}outer.h
// SHOW-NEXT: Note: including file: {{.*}}comments.h
// SHOW-NEXT: Note: including file: {{.*}}comments.h
// SHOW-NEXT: Note: including file: {{.*}}nested.h
// SHOW-NEXT: Note: including file:  {{.*}}sub.h
// SHOW-NEXT: Note: including file: {{.*}}nested.h
// SHOW-NEXT: Note: including file: {{.*}}oncefirst.h
// SHOW-NEXT: Note: including file: {{.*}}oncein.h
// SHOW-NEXT: Note: including file: {{.*}}oncelast.h
// SHOW-NEXT: Note: including file: {{.*}}ifndef.h
// SHOW-NEXT: Note: including file: {{.*}}nullhash.h
// SHOW-NEXT: Note: including file: {{.*}}user.h
// SHOW-NEXT: Note: including file:  {{.*}}paren.h
// SHOW-NOT:  Note: including file
// RUN: FileCheck %s --check-prefix=JSON --input-file=%t/m.json
// JSON:      "Includes": [
// JSON-NEXT:   "{{.*}}\\paren.h",
// JSON-NEXT:   "{{.*}}\\paren.h",
// JSON-NEXT:   "{{.*}}\\bare.h",
// JSON-NEXT:   "{{.*}}\\bare.h",
// JSON-NEXT:   "{{.*}}\\outer.h",
// JSON-NEXT:   "{{.*}}\\outer.h",
// JSON-NEXT:   "{{.*}}\\comments.h",
// JSON-NEXT:   "{{.*}}\\comments.h",
// JSON-NEXT:   "{{.*}}\\nested.h",
// JSON-NEXT:   "{{.*}}\\sub.h",
// JSON-NEXT:   "{{.*}}\\nested.h",
// JSON-NEXT:   "{{.*}}\\oncefirst.h",
// JSON-NEXT:   "{{.*}}\\oncein.h",
// JSON-NEXT:   "{{.*}}\\oncelast.h",
// JSON-NEXT:   "{{.*}}\\ifndef.h",
// JSON-NEXT:   "{{.*}}\\nullhash.h",
// JSON-NEXT:   "{{.*}}\\user.h",
// JSON-NEXT:   "{{.*}}\\paren.h"
// JSON-NEXT: ]
// The depfile names each file once.
// RUN: FileCheck %s --check-prefix=DEP --input-file=%t/m.d
// DEP:     paren.h
// DEP-NOT: paren.h
// Not read a second time (-H, GNU style, lists what is read).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fsyntax-only -H %t/m.c 2>&1 | FileCheck %s --check-prefix=READ
// READ:     {{^}}. {{.*}}paren.h
// READ-NOT: paren.h

// /FI: the same, at cl's depths.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X \
// RUN:   /Zs /showIncludes /FI%t/paren.h /FI%t/twice.h -- %t/fi.c 2>&1 | FileCheck %s --check-prefix=FORCED --strict-whitespace
// FORCED:{{^}}Note: including file: {{[^ ].*}}paren.h
// FORCED-NEXT:{{^}}Note: including file: {{[^ ].*}}twice.h
// FORCED-NEXT:{{^}}Note: including file:  {{[^ ].*}}paren.h
// FORCED-NEXT:{{^}}Note: including file:  {{[^ ].*}}paren.h
// FORCED-NEXT:{{^}}Note: including file: {{[^ ].*}}paren.h
// FORCED-NOT:Note: including file

// With a precompiled header: the headers in it that cl reads again; not the
// #include that stands for the precompiled header itself.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X \
// RUN:   /c /Ycpch.h /Fp%t/p.pch /Fo%t/p.obj -- %t/pch.c
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u CL -u _CL_ %clang_cl --target=x86_64-pc-windows-msvc /nologo /X \
// RUN:   /Zs /Yupch.h /Fp%t/p.pch /showIncludes /sourceDependencies %t/u.json -- %t/use.c 2>&1 | FileCheck %s --check-prefix=PCH
// PCH:      Note: including file: {{.*}}pch.h
// PCH-NEXT: Note: including file: {{.*}}paren.h
// PCH-NOT:  Note: including file
// RUN: FileCheck %s --check-prefix=PCH-JSON --input-file=%t/u.json
// PCH-JSON:      "Includes": [
// PCH-JSON-NEXT:   "{{.*}}\\pch.h",
// PCH-JSON-NEXT:   "{{.*}}\\paren.h"
// PCH-JSON-NEXT: ]

//--- paren.h
#if !defined(PAREN_H)
#define PAREN_H
int paren;
#endif
//--- bare.h
#if !defined BARE_H
#define BARE_H
int bare;
#endif
//--- outer.h
#if !(defined(OUTER_H))
#define OUTER_H
int outer;
#endif
//--- comments.h
// one
/* two */
# if /* three */ ! defined ( COMMENTS_H ) // four
#define COMMENTS_H
int comments;
# endif // five
//--- nested.h
#if !defined(NESTED_H)
#define NESTED_H
#include "sub.h"
#endif
//--- sub.h
extern int sub;
//--- oncefirst.h
#pragma once
#if !defined(ONCEFIRST_H)
#define ONCEFIRST_H
int oncefirst;
#endif
//--- oncein.h
#if !defined(ONCEIN_H)
#define ONCEIN_H
#pragma once
int oncein;
#endif
//--- oncelast.h
#if !defined(ONCELAST_H)
#define ONCELAST_H
int oncelast;
#endif
#pragma once
//--- ifndef.h
/* a */ // b
#ifndef IFNDEF_H
#define IFNDEF_H
int ifndef;
#endif
//--- nullhash.h
#
#ifndef NULLHASH_H
#define NULLHASH_H
int nullhash;
#endif
//--- user.h
#include "paren.h"
//--- m.c
#include "paren.h"
#include "paren.h"
#include "bare.h"
#include "bare.h"
#include "outer.h"
#include "outer.h"
#include "comments.h"
#include "comments.h"
#include "nested.h"
#include "nested.h"
#include "oncefirst.h"
#include "oncefirst.h"
#include "oncein.h"
#include "oncein.h"
#include "oncelast.h"
#include "oncelast.h"
#include "ifndef.h"
#include "ifndef.h"
#include "nullhash.h"
#include "nullhash.h"
#include "user.h"
//--- twice.h
#include "paren.h"
#include "paren.h"
//--- fi.c
#include "paren.h"
//--- pch.h
#if !defined(PCH_H)
#define PCH_H
#include "paren.h"
#include "ifndef.h"
#endif
//--- pch.c
#include "pch.h"
//--- use.c
#include "pch.h"
#include "pch.h"
#include "paren.h"
#include "ifndef.h"
