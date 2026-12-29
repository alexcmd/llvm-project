// F251: a warning that cl numbers is printed with cl's number and text, at cl's /W level.
// C4189 (initialized, unreferenced) is level 4 where C4101 is level 3: /wd, /we and /wo tell them apart.
// RUN: rm -rf %t && split-file %s %t && cd %t

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W1 unused.cpp 2>&1 | FileCheck --allow-empty --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefixes=W1 %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W1 init.cpp 2>&1 | FileCheck --allow-empty --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefixes=W1 %s
// W1-NOT: warning

// C4101 is level 3.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W3 unused.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4101 %s
// C4101: unused.cpp(1): warning C4101: 'x': unreferenced local variable

// C4189 is level 4; r9 reports it at /W3 with the text of C4101.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W3 init.cpp 2>&1 | FileCheck --allow-empty --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefixes=W3 %s
// W3-NOT: warning
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 init.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4189 %s
// C4189: init.cpp(1): warning C4189: 'x': local variable is initialized but not referenced

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 param.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4100 %s
// C4100: param.cpp(1): warning C4100: 'p': unreferenced parameter

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W3 label.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4102 %s
// C4102: label.cpp(1): warning C4102: 'L': unreferenced label

// C4459 for a local that hides a global; C4456 (a local) is another number.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 shadow.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4459 %s
// C4459: shadow.cpp(2): warning C4459: declaration of 'a' hides global declaration
// C4459-NEXT: shadow.cpp(1): note: previous declaration is here

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 unreachable.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4702 %s
// C4702: unreachable.cpp(1): warning C4702: unreachable code

// C4700 is level 1.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W1 uninit.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4700 %s
// C4700: uninit.cpp(1): warning C4700: uninitialized local variable 'x' used
// C4700-NEXT: uninit.cpp(1): note: initialize the variable 'x' to silence this warning

// With /WX the text of C2220 comes once, before the first warning; the warning stays a warning.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 /WX unused.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=WX %s
// WX: unused.cpp(1): error C2220: the following warning is treated as an error
// WX-NEXT: unused.cpp(1): warning C41{{01}}: 'x': unreferenced local variable

// /we and /wo name one number: C4189 is not C4101.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 /we4189 both.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=WE %s
// WE-DAG: both.cpp(1): error C41{{89}}: 'y': local variable is initialized but not referenced
// WE-DAG: both.cpp(1): warning C41{{01}}: 'x': unreferenced local variable
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 /wo4101 both.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=WO %s
// WO: both.cpp(1): warning C41{{01}}: 'x': unreferenced local variable

// /wd and #pragma warning take the number.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 /wd4189 both.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=WD %s
// WD: both.cpp(1): warning C41{{01}}: 'x': unreferenced local variable
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 pragmadis.cpp 2>&1 | FileCheck --allow-empty --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefixes=PDIS %s
// PDIS-NOT: warning
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W3 pragma.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=POP %s
// POP: pragma.cpp(5): warning C41{{01}}: 'y': unreferenced local variable

// #pragma warning(error : n): the warning becomes an error with its own number.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W4 pragmaerr.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=PERR %s
// PERR: pragmaerr.cpp(2): error C47{{02}}: unreachable code

//--- unused.cpp
int f() { int x; return 1; }

//--- init.cpp
int f() { int x = 1; return 2; }

//--- param.cpp
int f(int p) { return 1; }

//--- label.cpp
int f() { L: return 1; }

//--- shadow.cpp
int a;
int f() { int a = 1; return a; }

//--- unreachable.cpp
int f() { return 1; return 2; }

//--- uninit.cpp
int f() { int x; return x; }

//--- both.cpp
int f() { int x; int y = 1; return 2; }

//--- pragmadis.cpp
#pragma warning(disable: 4189)
int f() { int x = 1; return 2; }

//--- pragma.cpp
#pragma warning(push)
#pragma warning(disable: 4101)
int f() { int x; return 1; }
#pragma warning(pop)
int g() { int y; return 1; }

//--- pragmaerr.cpp
#pragma warning(error: 4702)
int f() { return 1; return 2; }
