// F232: clang-cl /showIncludes lists the included headers only, not a
// sanitizer ignore list: cl 14.51 with /fsanitize=address (measured). A -MD
// depfile of the clang driver keeps the ignore list, so build tools that read
// depfiles still rebuild when it changes.

// RUN: rm -rf %t && split-file %s %t

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /fsanitize=address \
// RUN:   /clang:-fsanitize-ignorelist=%t/user-ignore.txt /showIncludes -- %t/foo.c \
// RUN:   | FileCheck %s --check-prefix=SHOW --implicit-check-not=user-ignore
// SHOW: Note: including file: {{.*}}local.h

// RUN: %clang --target=x86_64-pc-windows-msvc -c -fsanitize=address \
// RUN:   -fsanitize-ignorelist=%t/user-ignore.txt -MD -MF %t/foo.d -o %t/foo.obj %t/foo.c
// RUN: FileCheck %s --check-prefix=DEP --input-file=%t/foo.d
// DEP: user-ignore.txt
// DEP: local.h

//--- user-ignore.txt
fun:foo
//--- local.h
int local;
//--- foo.c
#include "local.h"
