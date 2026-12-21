// REQUIRES: x86

// Check that an anti-dependency alias can't be used as an alternate name target.
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows %s -o %t.obj
// RUN: env LLD_IN_TEST=1 not lld-link -dll -noentry %t.obj -alternatename:sym=altsym 2>&1 | FileCheck %s
// CHECK: {{.*}}.obj : error LNK2001: unresolved external symbol sym
// CHECK-NEXT: {{.*}} : fatal error LNK1120: 1 unresolved externals

        .data
        .rva sym

        .weak_anti_dep altsym
        .set altsym,a

        .globl a
a:
        .word 1
