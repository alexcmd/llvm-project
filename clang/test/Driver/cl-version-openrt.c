// The fork identity appears in the clang-cl version line: openrt marker plus
// the commit, never a Microsoft product name.

// RUN: %clang_cl /clang:--version | FileCheck %s
// RUN: %clang_cl /clang:-fms-clang-identity --version | FileCheck %s
// RUN: %clang --driver-mode=cl -fms-clang-identity --version | FileCheck %s
// RUN: %clang --version | FileCheck %s
// CHECK: clang version {{.*}} (openrt {{[0-9a-f]+}})
// CHECK-NOT: Microsoft

// CL-IDENTITY: cl.exe has no --version: with the clang identity hidden (cl
// mode default) a bare --version is an unknown option (warning, then no
// input files), so CMake's generic ASM probe does not see "clang version".
// RUN: not %clang_cl --version 2>&1 | FileCheck %s --check-prefix=UNK
// RUN: not %clang_cl /nologo --version 2>&1 | FileCheck %s --check-prefix=UNK
// UNK-NOT: clang version
// UNK: warning D9002 : skipping unrecognized option '--version'
// UNK: error D8003 : missing source filename
// UNK-NOT: clang version

// With a source file it still compiles, as cl does.
// RUN: %clang_cl --version /DCL_VERSION_COMPILED /Zs -- %s 2>&1 | FileCheck %s --check-prefix=SRC
// SRC-NOT: clang version
// SRC: warning D9002 : skipping unrecognized option '--version'
// SRC: cl-version-openrt compiled
// SRC-NOT: clang version

// cl 14.51: D9002 in command-line order with the other unknown options; with
// /? no D9002 at all (the help is printed alone).
// RUN: not %clang_cl /nologo /foo --version /bar 2>&1 | FileCheck %s --check-prefix=ORDER
// ORDER: D9002 : skipping unrecognized option '/foo'
// ORDER-NEXT: D9002 : skipping unrecognized option '--version'
// ORDER-NEXT: D9002 : skipping unrecognized option '/bar'
// ORDER-NEXT: error D8003 : missing source filename
// RUN: %clang_cl /nologo /foo /? 2>&1 | FileCheck %s --check-prefix=HELP
// HELP-NOT: D9002

// A /clang:--version alongside keeps the clang output (and a bare one is not
// diagnosed then); a --version from a config file counts as bare.
// RUN: %clang_cl --version /clang:--version | FileCheck %s

#ifdef CL_VERSION_COMPILED
#pragma message("cl-version-openrt compiled")
#endif
