// CL-INHERITED-CTAD (P2582R1): class template argument deduction from
// inherited constructors. The expected results are those of cl 14.51 in
// /std:c++latest and in /std:c++17 and /std:c++20.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++23 -fsyntax-only -verify=expected,cxx23 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++20 -fsyntax-only -verify=expected,cxx20 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -std=c++17 -fsyntax-only -verify=expected,cxx20 %s

// expected-note@* 0+ {{}}
// cxx20-warning@* 0+ {{}}
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
#define SAME(X, ...) static_assert(same<decltype(X), __VA_ARGS__>, "")
int i;

namespace paper {
template <typename T> struct B { B(T); };
template <typename T> struct C : B<T> { using B<T>::B; };
template <typename T> struct D : B<T> {};
C c(42);
SAME(c, C<int>);
// Nothing is inherited here (cl accepts it in C++20 only).
D d(42); // expected-error {{no viable constructor or deduction guide}}

template <typename T> struct E : B<int> { using B<int>::B; };
E e(42); // expected-error {{no viable constructor or deduction guide}}

template <typename T, typename U, typename V> struct F { F(T, U, V); };
template <typename T, typename U> struct G : F<U, T, int> {
  using G::F::F;
};
#if __cplusplus > 202002L
G g(true, 'a', 1);
SAME(g, G<char, bool>);
#endif
} // namespace paper

namespace guides {
template <class T> struct B { B(T); };
B(bool) -> B<char>;
template <class T> struct C : B<T> { using B<T>::B; };
C c(true); // The guide of B is used in C++23 only.
#if __cplusplus > 202002L
SAME(c, C<char>);
#else
SAME(c, C<bool>);
#endif
} // namespace guides

namespace forms {
template <class T> struct B { B(T); B(T *, int); explicit B(T, T, T); };
template <class T> struct C : B<T> { using B<T>::B; };
C a{1};
SAME(a, C<int>);
C b = 1;
SAME(b, C<int>);
C c(&i, 1);
SAME(c, C<int>);
SAME(C(1.0), C<double>);
C copy(a);
SAME(copy, C<int>);
C d = {1, 2, 3}; // expected-error {{explicit}}
template <class T, class U = long> struct Default : B<T> { using B<T>::B; };
Default e(1);
SAME(e, Default<int, long>);
template <class T, class U> struct Extra : B<T> { using B<T>::B; };
Extra f(1); // expected-error {{no viable constructor or deduction guide}}
template <class T> struct Typedef : B<T> { using Base = B<T>; using Base::Base; };
Typedef g(1);
SAME(g, Typedef<int>);
#if __cplusplus > 201703L
template <class T> using Alias = C<T>;
Alias h(1);
SAME(h, C<int>);
#endif
} // namespace forms

namespace own {
// The class's own constructor is better for equal parameter types.
template <class T> struct B { B(); B(T); B(T *); };
template <class T> struct C : B<T> { using B<T>::B; C(T); };
C(int) -> C<long>;
C c(1);
SAME(c, C<long>);
template <class T> struct D : B<T> { using B<T>::B; D(T); };
D d(1);
SAME(d, D<int>);
D e(&i); // C++23: B(T *) is more specialized.
#if __cplusplus > 202002L
SAME(e, D<int>);
#else
SAME(e, D<int *>);
#endif
} // namespace own

#if __cplusplus > 202002L
namespace levels {
template <class T> struct A { A(T, int); };
template <class T> struct B : A<T> { using A<T>::A; };
template <class T> struct C : B<T> { using B<T>::B; };
C c(1.0, 2);
SAME(c, C<double>);
template <class T> struct P : A<T *> { using A<T *>::A; };
P p(&i, 1);
SAME(p, P<int>);
template <class T, class U> struct Two { Two(T, U); };
template <class T> struct Q : Two<T, int> { using Two<T, int>::Two; };
Q q(1.0, 1);
SAME(q, Q<double>);
} // namespace levels
#endif
