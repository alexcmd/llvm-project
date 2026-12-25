// CL-FILE-TYPES: cl 14.51 (observed) compiles .c, .cpp, .cxx, .cc and .ixx. Any
// other file is an object to it: D9024, and D9027 if nothing is linked; not a
// word about .obj, .lib, .res, .exp and .def but D9027. Under /E, /EP and /P it
// is a C source.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: cp t.cpp t.CXX && cp t.cpp t.cc && cp t.h t.hpp && cp t.h t.i && cp t.h t.ii && cp t.h noext
// RUN: cp t.h t.res && cp t.h t.exp && cp t.h t.def && cp t.h t.obj && cp t.h t.lib

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- t.cpp t.CXX t.cc 2>&1 \
// RUN:   | FileCheck %s --check-prefix=SOURCES --implicit-check-not=warning
// SOURCES-COUNT-3: "-cc1"

// No .pch for a header and no compile of a .i.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- t.h t.hpp t.i t.ii noext 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OTHER --implicit-check-not='"-cc1"'
// OTHER:      warning D9024 : 't.h' is not a known kind of source file
// OTHER-NEXT: warning D9027 : source file 't.h' ignored
// OTHER-NEXT: warning D9024 : 't.hpp'
// OTHER-NEXT: warning D9027 : source file 't.hpp' ignored
// OTHER-NEXT: warning D9024 : 't.i'
// OTHER-NEXT: warning D9027 : source file 't.i' ignored
// OTHER-NEXT: warning D9024 : 't.ii'
// OTHER-NEXT: warning D9027 : source file 't.ii' ignored
// OTHER-NEXT: warning D9024 : 'noext'
// OTHER-NEXT: warning D9027 : source file 'noext' ignored

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- t.obj t.lib t.res t.exp t.def 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LINKER --implicit-check-not=D9024
// LINKER-COUNT-5: warning D9027

// Passed to the linker as it is.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -fuse-ld=lld -### -- t.cpp noext 2>&1 | FileCheck %s --check-prefix=LINK
// LINK: warning D9024 : 'noext'
// LINK-NOT: D9027
// LINK: "-cc1"
// LINK: "noext"

// /TC and /TP make it a source.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP -### -- t.h noext 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TP --implicit-check-not=warning
// TP-COUNT-2: "-x" "c++"

// Assembly and LLVM IR stay inputs of their own.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- t.s t.ll 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OWN --implicit-check-not=warning
// OWN: "-cc1as"
// OWN: "-x" "ir"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP -- t.h t.hpp t.i noext 2>%t/err | FileCheck %s --check-prefix=EP
// RUN: FileCheck %s --check-prefix=EP-ERR --implicit-check-not=warning --input-file=%t/err
// EP-NOT: plus
// EP-COUNT-4: plainc
// EP-ERR: t.h
// EP-ERR: noext

// CL-NO-ACTION: D9021 ends a run that had nothing to do, on stdout (stderr with
// /E, /EP and /P); exit code 0 also with /WX, no word about the options.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /WX /O2 /W4 /MD /c -- t.obj 2>%t/err >%t/out
// RUN: FileCheck %s --check-prefix=D9027 --input-file=%t/err
// RUN: FileCheck %s --check-prefix=D9021 --input-file=%t/out
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- t.h 2>/dev/null | FileCheck %s --check-prefix=D9021
// D9027:     warning D9027 : source file 't.obj' ignored{{.*$}}
// D9027-NOT: {{.}}
// D9021:     {{^}}clang-cl : Command line warning D9021 : no work to do{{$}}
// D9021-NOT: {{.}}
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /P -- t.obj 2>%t/err | count 0
// RUN: FileCheck %s --check-prefix=PREP --input-file=%t/err
// PREP:      warning D9027
// PREP-NEXT: warning D9021{{.*$}}
// PREP-NOT:  {{.}}

// Not when there is a source.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- t.cpp t.obj 2>&1 | FileCheck %s --check-prefix=WORK
// WORK-NOT: D9021
// WORK:     D9027
// WORK-NOT: D9021

//--- t.cpp
int x;
//--- t.s
//--- t.ll
//--- t.h
#ifdef __cplusplus
plus
#else
plainc
#endif
