// clang-cl reports a failed compile through the cl.exe exit path (2). The
// status is probed by hand; lit checks the diagnostic only.
// RUN: not %clang_cl /c %s/no-such-source.c 2>&1 | FileCheck %s
// RUN: not %clang_cl /c /Tp%s/no-such-source.x 2>&1 | FileCheck %s --check-prefix=CXX
// CHECK: {{^}}c1: fatal error C1083: Cannot open source file: '{{.*}}no-such-source.c': No such file or directory
// CXX: {{^}}c1xx: fatal error C1083: Cannot open source file: '{{.*}}no-such-source.x': No such file or directory
