// Note: %s and %S must be preceded by --, otherwise it may be interpreted as a
// command-line option, e.g. on Mac where %s is commonly under /Users.

// REQUIRES: x86-registered-target
// RUN: %clang_cl --target=x86_64-windows-msvc -E /experimental:deterministic /pathmap:%p=x:/path-to/ -- %s | FileCheck %s --check-prefix CHECK-REPRODUCABLE
// The prefix is replaced and nothing else (cl 19.44: "x:/path-to/\\cl-pathmap.c",
// ".\\cl-pathmap.c").
// CHECK-REPRODUCABLE: filename: "x:/path-to/{{(\\\\|/)}}cl-pathmap.c"
// CHECK-REPRODUCABLE-NOT: filename:

// RUN: %clang_cl -E /experimental:deterministic /pathmap:%p=. -- %s | FileCheck %s --check-prefix CHECK-SIMPLE
// CHECK-SIMPLE: filename: ".{{(\\\\|/)}}cl-pathmap.c"
// CHECK-SIMPLE-NOT: filename:
filename: __FILE__
