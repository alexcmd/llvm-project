// CL-EH-MODEL: cl /EHsc (c: extern "C" functions do not throw) warns C4297
// when a throw leaves an extern "C" function; not without c.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fexternc-nounwind -fsyntax-only -verify=c %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fasync-exceptions -fms-externc-nothrow-warning -fsyntax-only -verify=c %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -Wno-microsoft-eh-no-unwind -fms-externc-nothrow-warning -fsyntax-only -verify=c %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fsyntax-only -verify=noc %s
// noc-no-diagnostics

extern "C" void ec(int k) { // c-note {{function declared non-throwing here}}
  if (k)
    throw 1; // c-warning {{'ec' has a non-throwing exception specification but can still throw}}
}
extern "C" void ok(int k) {
  try {
    throw k;
  } catch (...) {
  }
}
void cpp(int k) { if (k) throw 1; }
