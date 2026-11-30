// CL-EH-NO-UNWIND: cl 19.44 (observed) without /EHs, /EHa or /GX compiles try
// and throw. C4530 comes for the first try of the file that is not disabled,
// not in a system header and not in a template that is never instantiated;
// nothing for a throw. The predefined macros are those without exceptions.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -std=c++17 -Wno-microsoft-eh-no-unwind -fsyntax-only -verify=off %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s
// off-no-diagnostics

#if defined(_CPPUNWIND) || defined(__cpp_exceptions)
#error exceptions
#endif

void h();
void t() { throw 1; } // std-error {{cannot use 'throw' with exceptions disabled}}
template <class T> void u() {
  try { h(); } catch (int) {}
}
template <class T> void v() {
  try { h(); } catch (int) {} // std-error 2 {{cannot use 'try' with exceptions disabled}}
}
#pragma warning(push)
#pragma warning(disable : 4530)
void f() {
  try { h(); } catch (int) {} // std-error {{cannot use 'try' with exceptions disabled}}
}
#pragma warning(pop)
void g() {
  v<int>(); // std-note {{in instantiation}}
  try { h(); } catch (int) { throw; } // cl-warning {{'try' without '/EHsc'}} std-error {{cannot use 'try' with exceptions disabled}} std-error {{cannot use 'throw' with exceptions disabled}}
}
