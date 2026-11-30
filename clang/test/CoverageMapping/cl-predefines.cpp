// REQUIRES: x86-registered-target
// The functions that cl mode defines in the predefines (the EH and RTTI types)
// have no coverage mapping: they are in no file (assertion).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:-S /clang:-emit-llvm /clang:-o%t.ll -fprofile-instr-generate -fcoverage-mapping -Xclang -dump-coverage-mapping -- %s | FileCheck %s

// CHECK: ?f@@YAHXZ:
// CHECK-NEXT: File 0, [[@LINE+2]]:9 -> [[@LINE+2]]:22 = #0
// CHECK-NOT: :{{$}}
int f() { return 1; }
