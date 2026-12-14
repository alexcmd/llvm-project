// REQUIRES: x86-registered-target
// F147: an include cycle (a.h -> b.h -> a.h with ordinary include guards, as
// the STL headers have) made the JMC file list recurse forever and crash
// clang-cl /JMC /Z7. cl.exe orders the flag bytes by first close of each file:
// the inner a.h closes first, then b.h, then c.h (its b.h is guarded), main last.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -debug-info-kind=constructor -fjmc -I %S/Inputs -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Z7 /JMC -I %S/Inputs -Fo%t.obj -- %s
// RUN: llvm-objdump -t %t.obj | FileCheck %s --check-prefix=OBJ

#include "jmc-cycle-a.h"
#include "jmc-cycle-c.h"

int f(void) { return jmc_cycle_a(); }

// CHECK: !llvm.msvc.jmc.files = !{![[A:[0-9]+]], ![[B:[0-9]+]], ![[C:[0-9]+]], ![[M:[0-9]+]]}
// CHECK-DAG: ![[A]] = !DIFile(filename: "{{.*}}jmc-cycle-a.h"
// CHECK-DAG: ![[B]] = !DIFile(filename: "{{.*}}jmc-cycle-b.h"
// CHECK-DAG: ![[C]] = !DIFile(filename: "{{.*}}jmc-cycle-c.h"
// CHECK-DAG: ![[M]] = !DIFile(filename: "{{.*}}jmc-file-list-cycle.c"

// The flag bytes of .msvcjmc, by offset.
// OBJ-DAG: 0x00000000 __{{[0-9A-F]+}}_jmc-cycle-a@h
// OBJ-DAG: 0x00000001 __{{[0-9A-F]+}}_jmc-cycle-b@h
// OBJ-DAG: 0x00000002 __{{[0-9A-F]+}}_jmc-cycle-c@h
// OBJ-DAG: 0x00000003 __{{[0-9A-F]+}}_jmc-file-list-cycle@c
// OBJ-DAG: __CheckForDebuggerJustMyCode
