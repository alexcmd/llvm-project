// cl compiles std.ixx, a source of its own, without a warning: 'std' is not
// reserved, and C5244 can be turned off by its number.
// RUN: rm -rf %t && mkdir -p %t && cd %t && echo "extern int x;" > x.h
// RUN: %clang_cl /c /std:c++20 /TP /interface /I. -Xclang -verify -- %s
export module std.part; // no warning
#include <x.h> // expected-warning {{attaches the declarations to the named module 'std.part'}}
#pragma warning(disable : 5244)
#include <x.h>
