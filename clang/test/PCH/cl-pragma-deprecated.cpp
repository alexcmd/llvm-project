// CL-PRAGMA-DEPRECATED: the names marked in a precompiled header stay marked in
// its users (cl 19.51, observed), through a chained PCH too.

// RUN: rm -rf %t && mkdir -p %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -emit-pch -o %t/a.pch %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -include-pch %t/a.pch -fsyntax-only -DUSE1 -verify=one %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -include-pch %t/a.pch -emit-pch -o %t/b.pch -DHEADER2 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -include-pch %t/b.pch -fsyntax-only -DUSE1 -DUSE2 -verify=one,two %s

#if !defined(HEADER2) && !defined(USE1)
void old1();
void old2();
void fine();
#define old_macro 1
#pragma deprecated(old1, never_declared)
#elif !defined(USE1)
// A name the first PCH holds unmarked.
#pragma deprecated(old2)
#else
void t1() {
  old1(); // one-warning {{'old1': name was marked as #pragma deprecated}}
  fine();
  int i = old_macro;
  (void)i;
}
int never_declared; // one-warning {{'never_declared': name was marked as #pragma deprecated}}
#endif
#ifdef USE2
void t2() {
  old2(); // two-warning {{'old2': name was marked as #pragma deprecated}}
}
#endif
