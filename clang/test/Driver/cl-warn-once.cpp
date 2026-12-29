// CL-WO: cl.exe 14.51 reports /wo<n> and #pragma warning(once:n) one time per source file, at the warning's own level.

// RUN: %clang_cl /W4 /c -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %clang_cl /W4 /wo4100 /c -### -- %s 2>&1 | FileCheck --check-prefix=ON %s
// RUN: %clang_cl /wo4100 /W4 /c -### -- %s 2>&1 | FileCheck --check-prefix=ON %s
// RUN: %clang_cl /W4 /we4100 /wo4100 /c -### -- %s 2>&1 | FileCheck --check-prefix=ON %s
// RUN: %clang_cl /W4 /wo4100 /wd4100 /c -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %clang_cl /W4 /wo4100 /w34100 /c -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// NONE-NOT: "-fms-warn-once
// ON-NOT: "-Werror=unused-parameter"
// ON: "-Wunused-parameter" "-fms-warn-once=4100"

// RUN: %clang_cl -fno-ms-cl-diagnostics /W4 -fsyntax-only -- %s 2>&1 | FileCheck --match-full-lines --check-prefix=EACH %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /W4 /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=ONCE %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /W4 /wd4100 /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=ONCE %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics /W4 /WX /we4100 /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefixes=WXOWN,ONCE %s
// RUN: not %clang_cl /W4 /WX /we4100 /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefixes=WX,ONCECL %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /W3 /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=OFF %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /w /wo4100 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=OFF %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /W4 /DPRAGMA -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=PRAGMA %s
// RUN: %clang_cl -fno-ms-cl-diagnostics /W3 /DPRAGMA -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=OFF %s

// EACH-COUNT-2: {{.*}}warning: unused parameter {{.*}}
// WXOWN: error: the following warning is treated as an error
// WX: error C2220: the following warning is treated as an error
// ONCECL: warning C4100: 'a': unreferenced parameter
// ONCECL-NOT: unreferenced parameter
// ONCE: warning: unused parameter 'a'
// ONCE-NOT: unused parameter
// OFF-NOT: unused parameter

// PRAGMA: unused parameter 'c'
// PRAGMA-NOT: unused parameter 'd'
// PRAGMA: unused parameter 'e'
// PRAGMA: unused parameter 'f'
// PRAGMA-NOT: unused parameter 'g'
// PRAGMA: unused parameter 'h'

#ifndef PRAGMA
void fa(int a) {}
void fb(int b) {}
#else
#pragma warning(once : 4100)
void fc(int c) {}
void fd(int d) {}
#pragma warning(default : 4100)
void fe(int e) {}
void ff(int f) {}
#pragma warning(push)
// The first report counts for the whole file.
#pragma warning(once : 4100)
void fg(int g) {}
#pragma warning(pop)
void fh(int h) {}
#endif
