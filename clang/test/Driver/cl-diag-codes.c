// F251: the C warnings cl accepts a program with keep their number and text, and their /W level.
// RUN: rm -rf %t && split-file %s %t && cd %t

// C4013 is level 3, as cl.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W1 implicit.c 2>&1 | FileCheck --allow-empty --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefixes=W1 %s
// W1-NOT: warning
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W3 implicit.c 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4013 %s
// C4013: implicit.c(1): warning C4013: 'g' undefined; assuming extern returning int

// C4047 is level 1; the text stays clang's.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /W1 ptr.c 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C4047 %s
// C4047: ptr.c(1): warning C4047: incompatible pointer to integer conversion returning 'int *' from a function with result type 'int'; dereference with *

// In C a missing ';' before a type keyword is C2143 (in C++, C2144).
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs semi.c 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2143 %s
// C2143: semi.c(1): error C2143: expected ';' at end of declaration

//--- implicit.c
int f() { return g(1); }

//--- ptr.c
int f(int *p) { return p; }

//--- semi.c
int f() { int a int b; return a; }
