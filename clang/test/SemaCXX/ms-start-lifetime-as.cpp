// CL-START-LIFETIME: __builtin_start_lifetime_as and _as_array are function
// templates cl 14.51 declares by itself in /std:c++23preview and
// /std:c++latest; std::start_lifetime_as[_array] calls them.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++23 -fms-predeclare-eh-types \
// RUN:   -fsyntax-only -verify=cxx23 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++20 -fms-predeclare-eh-types \
// RUN:   -fsyntax-only -verify=cxx20 -DOLD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /std:c++latest \
// RUN:   -Xclang -verify=cxx23 -- %s

#ifdef OLD
int *old(void *p) {
  return __builtin_start_lifetime_as<int>(p); // cxx20-error 1+ {{}}
}
#else
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
struct Incomplete;
struct NonTrivial { NonTrivial(int); ~NonTrivial(); };
typedef void Fn(int);

void test(void *p, const void *cp, volatile void *vp, const volatile void *cvp) {
  static_assert(same<decltype(__builtin_start_lifetime_as<int>(p)), int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as<int>(cp)), const int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as<int>(vp)), volatile int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as<int>(cvp)), const volatile int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as_array<int>(p, 2)), int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as_array<int>(cp, 2)), const int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as_array<int>(vp, 2)), volatile int *>);
  static_assert(same<decltype(__builtin_start_lifetime_as_array<int>(cvp, 2)), const volatile int *>);
  static_assert(noexcept(__builtin_start_lifetime_as<int>(p)));
  static_assert(noexcept(__builtin_start_lifetime_as_array<int>(p, 2)));
  Incomplete *i = ::__builtin_start_lifetime_as<Incomplete>(p);
  NonTrivial *n = __builtin_start_lifetime_as<NonTrivial>(p);
  int(*a)[3] = __builtin_start_lifetime_as<int[3]>(p);
  void *v = __builtin_start_lifetime_as<void>(p);
  Fn *f = __builtin_start_lifetime_as<Fn>(p);
  const int *c = __builtin_start_lifetime_as<const int>(p);
  __builtin_start_lifetime_as<int &>(p); // cxx23-error {{no matching function for call to '__builtin_start_lifetime_as'}}
  __builtin_start_lifetime_as(p); // cxx23-error {{no matching function for call to '__builtin_start_lifetime_as'}}
}
int g;
constexpr int *cx = __builtin_start_lifetime_as<int>(&g); // cxx23-error {{must be initialized by a constant expression}}
#endif
// cxx23-note@* 0+ {{}}
// cxx20-note@* 0+ {{}}
