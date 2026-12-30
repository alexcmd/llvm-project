// CL-NOEXCEPT-TYPES: with /Zc:noexceptTypes- (-fms-no-noexcept-types) cl keeps
// the C++14 rules: noexcept is not part of the function type.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fexceptions -fcxx-exceptions -std=c++17 \
// RUN:   -fms-no-noexcept-types -fsyntax-only -verify=off %s
// cl 14.51 prints nothing for the redefinition below in C++14; the driver turns clang's C++17 mangling notice off.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fexceptions -fcxx-exceptions -std=c++14 \
// RUN:   -Wno-c++17-compat-mangling -fsyntax-only -verify=off %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -fms-compatibility -fexceptions -fcxx-exceptions -std=c++17 \
// RUN:   -DIN_TYPE -fsyntax-only -verify=on %s

#ifdef IN_TYPE
#if __cpp_noexcept_function_type != 201510L
#error
#endif
// on-no-diagnostics
#elif defined(__cpp_noexcept_function_type)
#error
#endif

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

void n() noexcept;
void t();
#ifdef IN_TYPE
constexpr bool InType = true;
#else
constexpr bool InType = false;
#endif

static_assert(same<void (*)(), void (*)() noexcept> == !InType, "");
static_assert(same<decltype(n), decltype(t)> == !InType, "");

void f(void (*)()) {} // off-note {{previous definition is here}}
void f(void (*)() noexcept) {} // off-error {{redefinition of 'f'}}

#ifndef IN_TYPE
typedef void (*TN)() noexcept; // off-error {{exception specifications are not allowed in typedefs}}
#endif
typedef void (*TT)() throw(); // cl accepts throw() there in every mode

// Declared with noexcept, a pointer has it; a deduced type has not.
void (*p)() noexcept;
void (*arr[2])() noexcept;
void (**pp)() noexcept;
struct S { void f() noexcept; };
void (S::*pm)() noexcept;
S s;
auto a = p;
auto a2 = n;
auto *a3 = &n;
auto &&a4 = n;
decltype(p) d;
decltype(auto) da = p;
auto am = &S::f;
static_assert(noexcept(n()), "");
static_assert(noexcept(p()), "");
static_assert(noexcept(arr[0]()), "");
static_assert(noexcept((s.*pm)()), "");
static_assert(noexcept(s.f()), "");
static_assert(noexcept(a()) == InType, "");
static_assert(noexcept(a2()) == InType, "");
static_assert(noexcept(a3()) == InType, "");
static_assert(noexcept(a4()) == InType, "");
static_assert(noexcept(d()) == InType, "");
static_assert(noexcept(da()) == InType, "");
static_assert(noexcept((s.*am)()) == InType, "");
