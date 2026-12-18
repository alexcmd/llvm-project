// cl /sourcelink<file>: the file's text, unchecked, goes into
// !llvm.ms.sourcelink (S_SOURCELINK in the CodeView, as MSVC 14.51).
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/sl.json %t/a.c -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/bad.json %t/a.c -o - | FileCheck --check-prefix=BAD %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor %t/a.c -o - | FileCheck --check-prefix=NONE %s

// CHECK: !llvm.ms.sourcelink = !{![[N:[0-9]+]]}
// CHECK: ![[N]] = !{!"{\22documents\22:{\22*\22:\22https://example.invalid/*\22}}\0A"}
// BAD: !llvm.ms.sourcelink = !{![[N:[0-9]+]]}
// BAD: ![[N]] = !{!"not json at all\0A"}
// NONE-NOT: llvm.ms.sourcelink

//--- a.c
int f(int a) { return a + 1; }
//--- sl.json
{"documents":{"*":"https://example.invalid/*"}}
//--- bad.json
not json at all
