// CL-ATTR-AFTER-PTR: in an alias declaration cl 19.44's C5030 for an unknown
// attribute after a ptr-operator depends on how the type is written
// (observed); unknown attributes after the trailing return type of a lambda
// are silent (not after that of a function). C5222 (/std:c++20) comes with
// C5030 for a name without a scope.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++20 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++17 -fsyntax-only -verify=cl17 %s

struct S { typedef int T; };
union U {};
enum E {};
template <class> struct V {};
namespace N { struct C {}; }
typedef int I;

// Silent.
using A1 = int * [[foo]];
using A2 = char * [[clang::noderef]];
using A3 = unsigned int * [[clang::noderef]];
using A4 = long * [[clang::noderef]];
using A5 = const int * [[clang::noderef]];
using A6 = S * [[clang::noderef]];
using A7 = E * [[clang::noderef]];
using A8 = N::C * [[clang::noderef]];
using A9 = void * [[gnu::unused]];
using A10 = int * * [[clang::noderef]];
using A11 = I * [[deprecated]];
// C5030.
using B1 = I * [[foo]]; // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{'foo': all unscoped attribute names are reserved}} cl17-warning {{unknown attribute 'foo' ignored}}
using B2 = I * [[clang::noderef]]; // cl-warning {{unknown attribute 'clang::noderef' ignored}} cl17-warning {{unknown attribute 'clang::noderef' ignored}}
using B3 = signed * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B4 = unsigned * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B5 = struct S * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B6 = enum E * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B7 = V<int> * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B8 = S::T * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B9 = ::S * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B10 = decltype(0) * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B11 = int S::* [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using B12 = const I * [[gnu::unused]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}
using F = float;
using B13 = F * [[clang::ext_vector_type(4)]]; // cl-warning {{unknown attribute 'clang::ext_vector_type' ignored}} cl17-warning {{unknown attribute}}
template <class T> using B14 = T * [[clang::noderef]]; // cl-warning {{unknown attribute}} cl17-warning {{unknown attribute}}

// Trailing return types.
auto l1 = []() -> int * [[foo]] { return nullptr; };
auto l2 = []() -> int * [[clang::noderef]] { return nullptr; };
auto f1() -> int * [[foo]]; // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{reserved}} cl17-warning {{unknown attribute 'foo' ignored}}
auto f2() -> int * [[clang::noderef]]; // cl-warning {{unknown attribute 'clang::noderef' ignored}} cl17-warning {{unknown attribute}}

// C5222 in other places.
[[foo]] int x1; // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{'foo': all unscoped attribute names are reserved for future standardization}} cl17-warning {{unknown attribute 'foo' ignored}}
[[bar::foo]] int x2; // cl-warning {{unknown attribute 'bar::foo' ignored}} cl17-warning {{unknown attribute 'bar::foo' ignored}}
int * [[foo]] x3; // cl-warning {{unknown attribute 'foo' ignored}} cl-warning {{reserved}} cl17-warning {{unknown attribute 'foo' ignored}}
