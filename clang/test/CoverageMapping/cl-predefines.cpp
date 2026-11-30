// REQUIRES: x86-registered-target
// The functions that cl mode defines in the predefines (the EH and RTTI types)
// have no coverage mapping: they are in no file (assertion).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-S /clang:-emit-llvm /clang:-o%t.ll -fprofile-instr-generate -fcoverage-mapping -Xclang -dump-coverage-mapping -- %s | FileCheck %s

// A #line with the name of the predefines is in a file.
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -emit-llvm-only -fprofile-instrument=clang -fcoverage-mapping -dump-coverage-mapping %s | FileCheck --check-prefix=LINE %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -emit-llvm-only -fprofile-instrument=clang -fcoverage-mapping -dump-coverage-mapping "-DBODY={ return 3; }" %s | FileCheck --check-prefixes=LINE,MACRO %s
// LINE: _Z1fv:
// MACRO: _Z1mv:
// LINE: _Z1gv:
// LINE-NEXT: File 0,

// CHECK: ?f@@YAHXZ:
// CHECK-NEXT: File 0, [[@LINE+3]]:9 -> [[@LINE+3]]:22 = #0
// CHECK: ?g@@YAHXZ:
// CHECK-NOT: :{{$}}
int f() { return 1; }
#ifdef BODY
int m() BODY
#endif
#line 5 "<built-in>"
int g() { return 2; }
