// cl /sourcelink<file>: the file's text, unchecked, goes into
// !llvm.ms.sourcelink (S_SOURCELINK in the CodeView, as MSVC 14.51). CR LF
// becomes LF, and cl keeps at most (file size - 1) characters: a file without
// CR LF loses its last byte (observed, F223 probe D:\tmp\ort\f223\sl).
// RUN: rm -rf %t && mkdir %t
// RUN: echo -n '{"a":"b"}' > %t/nonl.json
// RUN: echo -e -n '{"a":"b"}\n' > %t/lf.json
// RUN: echo -e -n '{"a":"b"}\r\n' > %t/crlf.json
// RUN: echo -e -n '{"a":\r\n"b"}\r\n\r\n' > %t/two.json
// RUN: echo -n 'not json at all' > %t/bad.json
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/nonl.json %s -o - | FileCheck --check-prefix=NONL %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/lf.json %s -o - | FileCheck --check-prefix=LF %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/crlf.json %s -o - | FileCheck --check-prefix=CRLF %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/two.json %s -o - | FileCheck --check-prefix=TWO %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor -fms-sourcelink=%t/bad.json %s -o - | FileCheck --check-prefix=BAD %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -emit-llvm -gcodeview -debug-info-kind=constructor %s -o - | FileCheck --check-prefix=NONE %s

// NONL: !llvm.ms.sourcelink = !{![[N:[0-9]+]]}
// NONL: ![[N]] = !{!"{\22a\22:\22b\22"}
// LF: ![[N:[0-9]+]] = !{!"{\22a\22:\22b\22}"}
// CRLF: ![[N:[0-9]+]] = !{!"{\22a\22:\22b\22}\0A"}
// TWO: ![[N:[0-9]+]] = !{!"{\22a\22:\0A\22b\22}\0A\0A"}
// BAD: ![[N:[0-9]+]] = !{!"not json at al"}
// NONE-NOT: llvm.ms.sourcelink

int f(int a) { return a + 1; }
