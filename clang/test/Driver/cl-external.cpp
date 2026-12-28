// cl 19.44 (observed): /external:W<n> shows in external headers the warnings
// of cl level <= n, whatever /W is; /external:anglebrackets (needs an
// /external:W<n>, D9007 otherwise) makes <...> includes external;
// /external:I alone is D9007 (here still searched: UnrealBuildTool passes
// /X /external:I <VC include>), a driver warning /WX leaves a warning.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W1 /W4 -- %s 2>&1 | FileCheck --check-prefix=W1 %s
// W1: cl-ext-levels.h(3,{{[0-9]+}}): warning: 'try' without '/EHsc'
// W1-NOT: cl-ext-levels.h

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W2 /W4 -- %s 2>&1 | FileCheck --check-prefix=W2 %s
// W2-DAG: cl-ext-levels.h(3,{{[0-9]+}}): warning: 'try' without '/EHsc'
// W2-DAG: cl-ext-levels.h(2,{{[0-9]+}}): warning: {{.*}}internal linkage but is not defined
// W2-NOT: unused

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W3 /W1 -- %s 2>&1 | FileCheck --check-prefix=W3 %s
// W3-DAG: cl-ext-levels.h(3,{{[0-9]+}}): warning: 'try' without '/EHsc'
// W3-DAG: cl-ext-levels.h(5,{{[0-9]+}}): warning: unused variable 'x'
// W3-DAG: cl-ext-levels.h(2,{{[0-9]+}}): warning: {{.*}}internal linkage but is not defined
// W3-NOT: unused parameter

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W4 /W4 -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// W4-DAG: cl-ext-levels.h(5,{{[0-9]+}}): warning: unused variable 'x'
// W4-DAG: cl-ext-levels.h(6,{{[0-9]+}}): warning: unused parameter 'p'

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W0 /W4 -- %s 2>&1 | FileCheck --check-prefix=W0 --allow-empty %s
// W0-NOT: cl-ext-levels.h

// /external:anglebrackets.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /I %S/Inputs/cl-external /external:anglebrackets /external:W1 /W4 -- %s 2>&1 | FileCheck --check-prefix=W1 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /I %S/Inputs/cl-external /external:anglebrackets /external:W1 /W4 -DQUOTED -- %s 2>&1 | FileCheck --check-prefix=QUOTED %s
// QUOTED-DAG: cl-ext-levels.h(5,{{[0-9]+}}): warning: unused variable 'x'
// QUOTED-DAG: cl-ext-levels.h(6,{{[0-9]+}}): warning: unused parameter 'p'
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /I %S/Inputs/cl-external /external:anglebrackets /W4 -- %s 2>&1 | FileCheck --check-prefix=ANGLENOW %s
// ANGLENOW: warning D9007 : '/external:anglebrackets' requires '/external:W'; option ignored
// ANGLENOW-DAG: cl-ext-levels.h(5,{{[0-9]+}}): warning: unused variable 'x'
// ANGLENOW-DAG: cl-ext-levels.h(6,{{[0-9]+}}): warning: unused parameter 'p'

// F170: the toolchain directories (%INCLUDE%, /imsvc) are not external and stay
// quiet, also if they are named external or the header is included with <...>;
// an external directory inside one shows its warnings. %EXTERNAL_INCLUDE% is
// external.
// RUN: env INCLUDE=%S/Inputs/cl-external EXTERNAL_INCLUDE= %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:W4 /W4 -- %s 2>&1 | FileCheck --check-prefix=W0 --allow-empty %s
// RUN: env INCLUDE=%S/Inputs/cl-external EXTERNAL_INCLUDE= %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:W4 /W4 /external:anglebrackets -- %s 2>&1 | FileCheck --check-prefix=W0 --allow-empty %s
// RUN: env INCLUDE=%S/Inputs/cl-external EXTERNAL_INCLUDE= %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:W4 /W4 /external:env:INCLUDE -- %s 2>&1 | FileCheck --check-prefix=W0 --allow-empty %s
// RUN: env INCLUDE=%S/Inputs EXTERNAL_INCLUDE=%S/Inputs/cl-external %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:W4 /W4 -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// RUN: env INCLUDE=%S/Inputs EXTERNAL_INCLUDE= %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W4 /W4 -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// RUN: env OPENRT_EXT=%S/Inputs/cl-external INCLUDE= EXTERNAL_INCLUDE= %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:env:OPENRT_EXT /external:W4 /W4 -- %s 2>&1 | FileCheck --check-prefix=W4 %s

// /external:I alone: D9007, still searched; /WX keeps it a warning.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /W4 /WX -- %s 2>&1 | FileCheck --check-prefix=EXTI %s
// EXTI: warning D9007 : '/external:I' requires '/external:W'; option ignored
// EXTI-NOT: error D9007
// EXTI-NOT: file not found

// With /WX, C2220 comes before the first warning; the end-of-TU warnings still come.
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc -fsyntax-only /external:I %S/Inputs/cl-external /external:W4 /W4 /WX -- %s 2>&1 | FileCheck --check-prefix=WX %s
// WX: cl-ext-levels.h(3,{{[0-9]+}}): error: the following warning is treated as an error
// WX: cl-ext-levels.h(2,{{[0-9]+}}): warning: {{.*}}internal linkage but is not defined

#ifdef QUOTED
#include "cl-ext-levels.h"
#else
#include <cl-ext-levels.h>
#endif
int main() { return 0; }
