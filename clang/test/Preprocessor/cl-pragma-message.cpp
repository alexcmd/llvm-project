// REQUIRES: x86-registered-target
// CL-PRAGMA-MESSAGE: cl 19.44 (observed): #pragma message prints its text alone
// on a line of the standard output, at any warning level, from any header, up
// to a NUL; not under /E, where the pragma is written with its macros expanded.
// Malformed ones are warnings (C4081, C4083), printed if only ')' is followed
// by something. L"" and u8"" are errors.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /w -- m.cpp > out.txt
// RUN: FileCheck --match-full-lines --check-prefix=OUT %s < out.txt
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs -- m.cpp > err.txt
// RUN: FileCheck --check-prefix=ERR --implicit-check-not=warning: %s < err.txt
// OUT: m.cpp
// OUT-NEXT: plain
// OUT-NEXT: abc
// OUT-NEXT: text 8
// OUT-NEXT: m.cpp(9): warning: hello
// OUT-NEXT: from _Pragma
// OUT-NEXT: in macro
// OUT-NEXT: in macro
// OUT-NEXT: tab{{	}}A \ " quote
// OUT-NEXT: second
// OUT-NEXT: nul
// OUT-EMPTY:
// OUT-NEXT: trail
// OUT-NEXT: in function
// OUT-NEXT: pushed 0
// OUT-NEXT: last
// OUT-NOT: {{.}}
// ERR: {{^}}m.cpp(9): warning: hello
// ERR: m.cpp(16,{{[0-9]+}}): warning: expected '(' in '#pragma message'
// ERR: m.cpp(17,{{[0-9]+}}): warning: expected end of directive in '#pragma message'
// ERR: m.cpp(18,{{[0-9]+}}): warning: expected string literal in '#pragma message'
// ERR: m.cpp(19,{{[0-9]+}}): warning: expected string literal in '#pragma message'
// ERR: m.cpp(20,{{[0-9]+}}): warning: expected ')' in '#pragma message'

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /w -- w.cpp | FileCheck --match-full-lines --check-prefix=ONLY %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /W0 -- w.cpp | FileCheck --match-full-lines --check-prefix=ONLY %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /WX /Wall -- w.cpp | FileCheck --match-full-lines --check-prefix=ONLY %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /external:I sys /external:W0 -- s.cpp | FileCheck --match-full-lines --check-prefix=SYS %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /imsvc sys -- s.cpp | FileCheck --match-full-lines --check-prefix=SYS %s
// ONLY: w.cpp
// ONLY-NEXT: only
// ONLY-NOT: {{.}}
// SYS: s.cpp
// SYS-NEXT: from sys
// SYS-NEXT: main
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs -- wide.cpp 2>&1 | FileCheck --check-prefix=WIDE %s
// WIDE: wide.cpp(1,{{[0-9]+}}): error:

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /EP -- m.cpp > e.txt 2> ee.txt
// RUN: FileCheck --check-prefix=E %s < e.txt
// RUN: FileCheck --check-prefix=EE --allow-empty %s < ee.txt
// E: #pragma message("plain")
// E: #pragma message("a" "b"
// E: #pragma message("text" " " "8")
// E: #pragma message "nopar"
// E: #pragma message("trail") junk
// EE-NOT: plain
// EE-NOT: warning

// Function templates: at each instantiation under /Zc:twoPhase- (the default),
// at the definition under /permissive-; members of class templates and class
// bodies again for each instantiation in both.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Fot.obj -- t.cpp | FileCheck --match-full-lines --check-prefix=TPL %s
// TPL: t.cpp
// TPL-NEXT: C body
// TPL-NEXT: C::m
// TPL-NEXT: after never
// TPL-NEXT: C body
// TPL-NEXT: end
// TPL-DAG: twice
// TPL-DAG: local
// TPL-DAG: twice
// TPL-DAG: local
// TPL-DAG: C::m
// TPL-DAG: C::o
// TPL-NOT: never
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /permissive- /Fot.obj -- t.cpp | FileCheck --match-full-lines --check-prefix=STRICT %s
// STRICT: t.cpp
// STRICT-NEXT: C body
// STRICT-NEXT: C::m
// STRICT-NEXT: C::o
// STRICT-NEXT: never
// STRICT-NEXT: after never
// STRICT-NEXT: twice
// STRICT-NEXT: local
// STRICT-NEXT: C body
// STRICT-NEXT: end
// STRICT-DAG: C::m
// STRICT-DAG: C::o
// STRICT-NOT: {{.}}

// #pragma GCC warning, and every mode but the cl rules, as before.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs -- gcc.cpp 2>&1 | FileCheck --check-prefix=GCC %s
// GCC: warning: gw [-W#pragma-messages]
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /clang:-fno-ms-cl-rules -- w.cpp 2>&1 | FileCheck --check-prefix=CLANG %s
// CLANG: w.cpp(1,9): warning: only [-W#pragma-messages]

//--- m.cpp
#pragma message("plain")
#pragma message("a" "b" \
   "c")
#define STR(x) #x
#define X(x) STR(x)
#define M "text"

#pragma message(M " " X(__LINE__))
#pragma message(__FILE__ "(" X(__LINE__) "): warning: hello")
_Pragma("message(\"from _Pragma\")")
#define DO __pragma(message("in macro"))
DO DO
#pragma message("tab\t\x41 \\ \" quote\nsecond")
#pragma message("nul\0after")
#pragma message("")
#pragma message "nopar"
#pragma message("trail") junk
#pragma message()
#pragma message(42)
#pragma message("unclosed"
void f() {
#pragma message("in function")
}
#if 0
#pragma message("skipped")
#endif
#pragma warning(push, 0)
#pragma message("pushed 0")
#pragma warning(pop)
#pragma message("last")
//--- w.cpp
#pragma message("only")
//--- sys/sy.h
#pragma message("from sys")
//--- s.cpp
#include <sy.h>
#pragma message("main")
//--- wide.cpp
#pragma message(L"wide")
//--- gcc.cpp
#pragma GCC warning "gw"
//--- t.cpp
template <class T> struct C {
#pragma message("C body")
  void m() {
#pragma message("C::m")
  }
  void o();
};
template <class T> void C<T>::o() {
#pragma message("C::o")
}
template <class T> void never() {
#pragma message("never")
}
#pragma message("after never")
template <class T> void twice() {
#pragma message("twice")
  struct L { void q() {
#pragma message("local")
  } };
  L l; l.q();
}
int main() { C<int> c; c.m(); c.o(); twice<int>(); twice<long>(); }
#pragma message("end")
