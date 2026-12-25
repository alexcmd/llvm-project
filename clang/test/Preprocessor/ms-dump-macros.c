// cl 14.51 (observed): /PD prints the macros defined at the end of the source,
// after the text of /E, /EP and /P, else to the standard output; /PH adds a
// #pragma file_hash for each file to the text, the main file last.
// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /EP /PD /Zc:preprocessor -- a.c | FileCheck %s --check-prefix=PD
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /c /Foa.obj /PD /Zc:preprocessor -- a.c | FileCheck %s --check-prefix=PDC
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /EP /PH -- a.c | FileCheck %s --check-prefix=PH
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /P /Fia.i /PD /PH /Zc:preprocessor -- a.c
// RUN: FileCheck %s --check-prefixes=PD,PH --input-file=a.i
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /EP /PD -- a.c 2>&1 | FileCheck %s --check-prefix=OFF
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /c /Foa.obj /PH -- a.c | FileCheck %s --check-prefix=OFF
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TC /EP -- a.c | FileCheck %s --check-prefix=OFF

// PD:      int x;
// PD:      {{^}}#define CAT(a, b) a ## b + # a "s" L'x'{{$}}
// PD:      {{^}}#define EMPTY() {{$}}
// PD-NOT:  GONE
// PD:      {{^}}#define NEG - 1{{$}}
// PD:      {{^}}#define VAR(a, ...) a __VA_ARGS__{{$}}

// PDC-NOT: int x;
// PDC:     {{^}}#define CAT(a, b) a ## b + # a "s" L'x'{{$}}

// PH:      {{^}}#pragma file_hash("{{.*}}h.h", SHA_256="7c725f30854a46033dd94f728ac6b08caf10845993cd3ed48e40079cdb0a76a6"){{$}}
// PH-NEXT: {{^}}#pragma file_hash("{{.*}}a.c", SHA_256="{{[0-9a-f]+}}"){{$}}
// PH-NOT:  file_hash

// OFF-NOT: #define
// OFF-NOT: file_hash

//--- h.h
int x;
//--- a.c
#include "h.h"
#include "h.h"
#define CAT(a,b)  a##b  +  #a "s" L'x'
#define EMPTY()
#define GONE 1
#undef GONE
#define NEG -1
#define VAR(a,...) a __VA_ARGS__
