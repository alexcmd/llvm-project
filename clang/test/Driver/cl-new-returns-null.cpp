typedef decltype(sizeof 0) size_t;
inline void *operator new(size_t) { return 0; }
void *operator new[](size_t) { return nullptr; }
struct S { void *operator new(size_t) { return 0; } };
void *operator new(size_t, int) throw() { return 0; }

// CL-NEW-RETURNS-NULL: cl 19.44 (observed) is silent on the null returns
// above at /W1../W4; C4595 (inline replacement operator new, line 2) at /W3.
// -Wnonnull and -Wnew-returns-null stay available by name.

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W1 -fsyntax-only -- %s 2>&1 | FileCheck --allow-empty --check-prefix=W1 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /W4 -Wnonnull -Wnew-returns-null -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=NAMED %s
// W1-NOT: warning
// W4: (2,{{[0-9]+}}): warning: replacement function 'operator new' cannot be declared 'inline' [-Winline-new-delete]
// W4-NOT: -Wnonnull
// W4-NOT: -Wnew-returns-null
// NAMED-DAG: [-Wnonnull]
// NAMED-DAG: [-Wnew-returns-null]
