// CL-FUNCTION-NAME-CONCAT: __FUNCTION__ and __FUNCSIG__ concatenated with string literals inside a template name the instance, not the template (cl 14.51, the strings of its object), also when the template comes from a PCH.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fms-cl-rules -std=c++20 -Wno-microsoft-string-literal-from-predefined -emit-pch -o %t %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fms-cl-rules -std=c++20 -Wno-microsoft-string-literal-from-predefined -include-pch %t -fsyntax-only -verify=pch %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fms-cl-rules -std=c++20 -Wno-microsoft-string-literal-from-predefined -fsyntax-only -verify=nopch %s

// nopch-no-diagnostics
#ifndef HEADER
#define HEADER
constexpr bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
template <class T> struct P {
  static constexpr const char *f() { return "p" __FUNCTION__ "q"; }
  template <class U> static constexpr const char *g() { return __FUNCSIG__ "|"; }
};
template <class T> constexpr const char *ft() { return "[" __FUNCTION__ "]"; }
#else
// pch-no-diagnostics
static_assert(eq(P<int>::f(), "pP<int>::fq"), "f");
static_assert(eq(P<char>::g<short>(), "const char *__cdecl P<char>::g<short>(void)|"), "g");
static_assert(eq(ft<long>(), "[ft]"), "ft");
#endif
