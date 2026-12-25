// cl /dynamicdeopt: the cc1 flags become the module flags that make the COFF
// AsmPrinter write the .pmd_* sections.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -fms-dynamic-deopt=a.obj %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -fms-dynamic-deopt=a.obj -fms-dynamic-deopt-alt %s -o - | FileCheck --check-prefixes=CHECK,ALT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -fms-dynamic-deopt=a.obj -fms-dynamic-deopt-no-inline %s -o - | FileCheck --check-prefixes=CHECK,NOINL %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm %s -o - | FileCheck --check-prefix=OFF %s

// Every function emitted stays out of line (cl keeps inlined ones too).
// CHECK: @llvm.compiler.used = {{.*(ptr @g[],].*ptr @f[],]|ptr @f[],].*ptr @g[],])}}
// OFF-NOT: llvm.compiler.used
// CHECK: !{i32 2, !"ms-dynamic-deopt", !"a.obj"}
// ALT: !{i32 2, !"ms-dynamic-deopt-alt", i32 1}
// NOINL: !{i32 2, !"ms-dynamic-deopt-no-inline", i32 1}
// OFF-NOT: !"ms-dynamic-deopt

static int g(int a) { return a * 2; }
int f(int a) { return g(a) + 1; }
