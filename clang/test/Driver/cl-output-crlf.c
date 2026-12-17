// REQUIRES: system-windows
// F50: what cl prints to the standard output has CRLF line ends: the source
// names, /showIncludes, the /Bd line, "Generating Code..." and "Compiling...".

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Bd /showIncludes -- a.c b.c c.cpp >out
// RUN: FileCheck --match-full-lines %s < out
// RUN: %python -c "d = open('out', 'rb').read(); assert d.count(b'\r\n') == d.count(b'\n') > 9, d"
// CHECK: a.c
// CHECK: Note: including file: {{.*}}h.h
// CHECK: Generating Code...
// CHECK: Compiling...
// CHECK: c.cpp

//--- h.h
int h;
//--- a.c
#include "h.h"
//--- b.c
#include "h.h"
//--- c.cpp
#include "h.h"
