// CL-ATTR-AFTER-PTR with Clang identity (-fms-clang-identity, the cc1
// default): a clang:: type attribute after a ptr-operator keeps clang's
// handling (it applies to the pointer type), as after the type. Without
// identity (clang-cl's default) it is C5030, as in cl 19.44.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -verify=id %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++20 -fsyntax-only -verify=cl %s

int * [[clang::annotate_type("x")]] p1; // cl-warning {{unknown attribute 'clang::annotate_type' ignored}}
int * [[clang::noderef]] p2; // cl-warning {{unknown attribute 'clang::noderef' ignored}} id-warning {{'clang::noderef' attribute ignored}}
int * [[clang::address_space(1)]] p3; // cl-warning {{unknown attribute 'clang::address_space' ignored}}
int & [[clang::annotate_type("y")]] r1 = *p1; // cl-warning {{unknown attribute 'clang::annotate_type' ignored}}
using F = float;
using P = F * [[clang::ext_vector_type(4)]]; // cl-warning {{unknown attribute 'clang::ext_vector_type' ignored}} id-error {{invalid vector element type 'F *' (aka 'float *')}}
#ifdef __clang__
static_assert(__is_same(decltype(p3), int [[clang::address_space(1)]] *) == false);
#endif
// Not a type attribute: C5030 in both modes.
int * [[clang::annotate("x")]] p4; // cl-warning {{unknown attribute 'clang::annotate' ignored}} id-warning {{unknown attribute 'clang::annotate' ignored}}
