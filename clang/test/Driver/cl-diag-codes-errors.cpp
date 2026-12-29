// F251: an error that cl numbers is printed as cl prints it, "file(line): error C2065: text".
// The text is cl's where its arguments are clang's; elsewhere clang's own text follows cl's number.
// One error per file; the implicit checks fail on a column, a caret line, a "[-W...]" name or a count.
// RUN: rm -rf %t && split-file %s %t && cd %t

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs undeclared.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2065 %s
// C2065: undeclared.cpp(1): error C2065: 'y': undeclared identifier

// A name followed by '(' is a function cl does not know (C3861), not C2065.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs notfoundfn.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C3861 %s
// C3861: notfoundfn.cpp(1): error C3861: 'g': identifier not found

// cl's notes ("see declaration of 'S'") are not clang's notes: the note keeps clang's text, without a column.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs member.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2039 %s
// C2039: member.cpp(2): error C2039: 'x': is not a member of 'S'

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs incomplete.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2079 %s
// C2079: incomplete.cpp(2): error C2079: variable has incomplete type 'S'
// C2079-NEXT: incomplete.cpp(1): note: forward declaration of 'S'

// The number of a redefinition follows the tokens: no initializer, so C2086 and not C2374.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs redefinition.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2086 %s
// C2086: redefinition.cpp(2): error C2086: redefinition of 'a'
// C2086-NEXT: redefinition.cpp(1): note: previous definition is here

// The number of a call without a viable function follows the candidates: the wrong count is C2660.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs argcount.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2660 %s
// C2660: argcount.cpp(2): error C2660: no matching function for call to 'f'
// C2660-NEXT: argcount.cpp(1): note: candidate function not viable: requires 1 argument, but 2 were provided

// A conversion no candidate takes is C2664.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs convert.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2664 %s
// C2664: convert.cpp(2): error C2664: no matching function for call to 'f'
// C2664-NEXT: convert.cpp(1): note: candidate function not viable: no known conversion from 'const char[2]' to 'int' for 1st argument

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs return.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2440 %s
// C2440: return.cpp(1): error C2440: cannot initialize return object of type 'int' with an lvalue of type 'const char[2]'

// A class without the operator is C2676.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs operator.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2676 %s
// C2676: operator.cpp(2): error C2676: invalid operands to binary expression ('S' and 'S')

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs deref.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2100 %s
// C2100: deref.cpp(1): error C2100: indirection requires pointer operand ('int' invalid)

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs ref.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2530 %s
// C2530: ref.cpp(1): error C2530: 'r': references must be initialized

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs template.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2955 %s
// C2955: template.cpp(2): error C2955: use of class template 'S' requires template arguments
// C2955-NEXT: template.cpp(1): note: template is declared here

// A missing ';' before a type keyword is C2144 (before an identifier, C2143).
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs semi.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C2144 %s
// C2144: semi.cpp(1): error C2144: expected ';' at end of declaration

//--- undeclared.cpp
int f() { return y; }

//--- notfoundfn.cpp
int f() { return g(1); }

//--- member.cpp
struct S {};
int f(S s) { return s.x; }

//--- incomplete.cpp
struct S;
void f() { S s; }

//--- redefinition.cpp
int a;
int a;

//--- argcount.cpp
void f(int);
void g() { f(1, 2); }

//--- convert.cpp
void f(int);
void g() { f("a"); }

//--- return.cpp
int g() { return "s"; }

//--- operator.cpp
struct S {};
S f(S a, S b) { return a + b; }

//--- deref.cpp
int f(int a) { return *a; }

//--- ref.cpp
int &r;

//--- template.cpp
template <class T> struct S {};
S x;

//--- semi.cpp
int f() { int a int b; return a; }
