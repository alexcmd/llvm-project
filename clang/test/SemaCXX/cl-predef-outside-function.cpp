// CL-PREDEF-SET: with the cl rules __FUNCTION__, __FUNCSIG__, __FUNCDNAME__
// (C2457) and __func__ (C3187, in C C2065) outside of a function body are
// errors, as in cl 14.51. In a template cl accepts them.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -std=c++20 -fms-cl-rules -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -x c -fms-cl-rules -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -std=c++20 -Wno-predefined-identifier-outside-function -fsyntax-only -verify=clang %s
// clang-no-diagnostics

const char *a = __FUNCTION__;     // cl-error {{'__FUNCTION__': predefined macro cannot appear outside of a function body}}
const char *b = __FUNCSIG__;      // cl-error {{'__FUNCSIG__': predefined macro cannot appear outside of a function body}}
const char *c = __FUNCDNAME__;    // cl-error {{'__FUNCDNAME__': predefined macro cannot appear outside of a function body}}
const char *d = __func__;         // cl-error {{'__func__': is only available within the body of a function}}

const char *in_body(void) { return __FUNCTION__; }

#ifdef __cplusplus
struct S {
  const char *m = __FUNCTION__;   // cl-error {{'__FUNCTION__': predefined macro cannot appear outside}}
  const char *n;
  S() : n(__FUNCTION__) {}
};
void def(const char *p = __FUNCTION__); // cl-error {{'__FUNCTION__': predefined macro cannot appear outside}}
auto lambda = [] { return __FUNCTION__; };
void local() {
  struct L {
    const char *m = __FUNCTION__;
  } l;
}

template <class T> struct TS {
  const char *m = __FUNCTION__;   // cl-warning {{predefined identifier is only valid inside function}}
};
TS<int> ts;
template <class T> void tf(const char *p = __FUNCTION__) {} // cl-warning {{predefined identifier is only valid inside function}}
void use() { tf<int>(); }
#endif
