// __FUNCTION__ is the name of the function with its scope, as cl writes it, and
// __func__ the name alone. Every string here was compared by cl 14.51.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++20 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++latest -Xclang -verify=cl -- %s
// cl-no-diagnostics

constexpr bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
#define NAMES(Function, Func)                                                  \
  static_assert(eq(__FUNCTION__, Function));                                   \
  static_assert(eq(__FUNCTION__ "", Function));                                \
  static_assert(eq(__func__, Func))

void f() { NAMES("f", "f"); }
template <class T> void t() { NAMES("t", "t"); }
template void t<int>();
extern "C" void c() { NAMES("c", "c"); }
long long operator""_q(unsigned long long) { NAMES("operator \"\"_q", "operator \"\"_q"); return 0; }
namespace { void an() { NAMES("`anonymous-namespace'::an", "an"); } }
namespace N { inline namespace I {
struct S {
  S() { NAMES("N::I::S::S", "S"); }
  ~S() { NAMES("N::I::S::~S", "~S"); }
  void m() { NAMES("N::I::S::m", "m"); }
  int operator+(int) { NAMES("N::I::S::operator +", "operator +"); return 0; }
  void operator()() { NAMES("N::I::S::operator ()", "operator ()"); }
  operator int() { NAMES("N::I::S::operator int", "operator int"); return 0; }
};
} }
template <class T> struct TS {
  void m() { NAMES("TS<int>::m", "m"); }
  template <class U> void u() { NAMES("TS<int>::u", "u"); }
};
template struct TS<int>;
template void TS<int>::u<char>();
int main() {
  an();
  [] { NAMES("main::<lambda_1>::operator ()", "operator ()"); }();
  [] { [] { NAMES("main::<lambda_2>::()::<lambda_1>::operator ()", "operator ()"); }(); }();
  struct L { void m() { NAMES("main::L::m", "m"); } };
}
int v = [] { NAMES("<lambda_1>::operator ()", "operator ()"); return 0; }();
auto a = [] { NAMES("<lambda>@a::operator ()", "operator ()"); };
