// F232: /sourceDependencies lists the included headers only, not the implicit
// inputs of -fdepfile-entry or a sanitizer ignore list. cl 14.51 (measured):
// /fsanitize=address /sourceDependencies -> "Includes" holds the headers only.

// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /fsanitize=address \
// RUN:   /clang:-fsanitize-ignorelist=%t/user-ignore.txt \
// RUN:   -Xclang -fdepfile-entry=%t/extra-input.txt \
// RUN:   /sourceDependencies %t/out.json -- %t/foo.c
// RUN: FileCheck %s --input-file=%t/out.json \
// RUN:   --implicit-check-not=user-ignore --implicit-check-not=extra-input
// CHECK:      "Includes": [
// CHECK-NEXT:   "{{.*}}local.h"
// CHECK-NEXT: ]

//--- user-ignore.txt
fun:foo
//--- extra-input.txt
x
//--- local.h
int local;
//--- foo.c
#include "local.h"
