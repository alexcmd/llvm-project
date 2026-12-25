// CL-TIME-REPORTS: /Bt, /Bt+, /d1reportTime and /d2cgsummary, in the format of
// cl 14.51 (observed), on stdout.

// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t && cd %t

// /Bt: a line after each compile. (cl has one for each of its two passes.)
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Bt a.c b.c 2>%t/bt.err \
// RUN:   | FileCheck %s --check-prefix=BT
// RUN: FileCheck %s --check-prefix=NOWARN --allow-empty --input-file=%t/bt.err
// NOWARN-NOT: warning
// BT:      {{^}}a.c{{$}}
// BT-NEXT: {{^ ?time\(.*clang.*\)=[0-9]+\.[0-9][0-9][0-9]s$}}
// BT:      {{^}}b.c{{$}}
// BT-NEXT: {{^ ?time\(.*clang.*\)=[0-9]+\.[0-9][0-9][0-9]s$}}

// /Bt+: also the start, the end and the source; BB on the first compile.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Bt+ a.c b.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BTP
// BTP: {{^ ?time\(.*clang.*\)=[0-9]+\.[0-9][0-9][0-9][0-9][0-9]s < [0-9]+ - [0-9]+ > BB \[.+a\.c\]$}}
// BTP: {{^ ?time\(.*clang.*\)=[0-9]+\.[0-9][0-9][0-9][0-9][0-9]s < [0-9]+ - [0-9]+ > \[.+b\.c\]$}}

// Also for /Zs and after an error; not for preprocessing.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /Bt a.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=ONE
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Bt /DBAD a.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=ERR,ONE
// ERR: error
// ONE: {{^ ?time\(}}
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /Bt a.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PP
// PP-NOT: time(
// PP-NOT: warning

// The linker gets /time or /time+; the later option replaces the earlier one.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -### /Bt a.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LINK
// LINK: "-out:a.exe"{{.*}} "-time"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -### /Bt /Bt+ a.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LINKP
// LINKP: warning D9025 : overriding '/Bt' with '/Bt+'
// LINKP: "-out:a.exe"{{.*}} "-time+"

// /d1reportTime: before code generation. Items in the order of their start, one
// more tab for what is inside another one; then by time, without the inner ones.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /d1reportTime /d2cgsummary r.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=RT --strict-whitespace
// RT:       {{^r\.cpp$}}
// RT-NEXT:  {{^Include Headers:$}}
// RT-NEXT:  {{^	Count: 2$}}
// RT-NEXT:  {{^		.+outer\.h: [0-9]+\.[0-9]+s$}}
// RT-NEXT:  {{^			.+inner\.h: [0-9]+\.[0-9]+s$}}
// RT-EMPTY:
// RT-NEXT:  {{^	Top 1 \(top-level only\):$}}
// RT-NEXT:  {{^		.+outer\.h: [0-9]+\.[0-9]+s$}}
// RT-EMPTY:
// RT-NEXT:  {{^	Total: [0-9]+\.[0-9]+s$}}
// RT-NEXT:  {{^Class Definitions:$}}
// RT-NEXT:  {{^	Count: [0-9]+$}}
// RT:       {{^		N::S: [0-9]+\.[0-9]+s$}}
// RT-NEXT:  {{^			N::S::I: [0-9]+\.[0-9]+s$}}
// RT:       {{^		V<int>: [0-9]+\.[0-9]+s$}}
// RT:       {{^	Total: [0-9]+\.[0-9]+s$}}
// RT-NEXT:  {{^Function Definitions:$}}
// RT-NEXT:  {{^	Count: [0-9]+$}}
// RT:       {{^		hi: [0-9]+\.[0-9]+s$}}
// RT:       {{^		N::S::operator \+: [0-9]+\.[0-9]+s$}}
// RT:       {{^		z: [0-9]+\.[0-9]+s$}}
// RT:       {{^		V<int>::get: [0-9]+\.[0-9]+s$}}
// RT:       {{^	Top [0-9]+ \(top-level only\):$}}
// RT:       {{^	Total: [0-9]+\.[0-9]+s$}}
// RT-NEXT:  {{^Elapsed Time before Code Generation:  [0-9]+\.[0-9]+ sec$}}
// RT-NEXT:  {{^Code Generation Summary$}}
// RT-NEXT:  {{^	Total Function Count: 3$}}
// RT-NEXT:  {{^	Elapsed Time: [0-9]+\.[0-9]+ sec$}}
// RT-NEXT:  {{^	Total Compilation Time: [0-9]+\.[0-9]+ sec$}}
// RT-NEXT:  {{^	Average time per function: [0-9]+\.[0-9]+ sec$}}
// RT-EMPTY:
// RT-NEXT:  {{^RdrReadProc Caching Stats$}}
// RT-NEXT:  {{^	Functions Cached: 0$}}
// RT:       {{^Elapsed Time after Code Generation:   [0-9]+\.[0-9]+ sec$}}

// An empty section; C classes; no code generation with /Zs.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /d1reportTime /d2cgsummary b.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EMPTY --strict-whitespace --implicit-check-not=Elapsed
// EMPTY:       {{^Include Headers:$}}
// EMPTY-NEXT:  {{^	Count: 0$}}
// EMPTY-EMPTY:
// EMPTY-NEXT:  {{^	Total: 0\.000000s$}}
// EMPTY-NEXT:  {{^Class Definitions:$}}
// EMPTY:       {{^		B: [0-9]+\.[0-9]+s$}}
// EMPTY:       {{^Function Definitions:$}}
// EMPTY:       {{^		b: [0-9]+\.[0-9]+s$}}

//--- a.c
#ifdef BAD
#error bad
#endif
int a(void) { return 0; }

//--- b.c
struct B { int i; };
int b(void) { return 0; }

//--- outer.h
#include "inner.h"
inline int hi() { return 1; }

//--- inner.h
#pragma once
int inner();

//--- r.cpp
#include "outer.h"
#include "inner.h"
namespace N {
struct S {
  struct I {};
  int operator+(int) { return 1; }
};
}
template <class T> struct V {
  T t;
  T get() { return t; }
};
int z() {
  V<int> v{1};
  return v.get() + hi();
}
