// CL-C5030: cl 19.51 (observed) knows no gnu:: or clang:: attribute: C5030
// (level 3) wherever it is, once for a name, also when the first one was under
// a disabled #pragma warning; C5222 goes with it. __has_cpp_attribute is 0 for
// them, so code that asks first does not get C5030. The attribute is ignored
// whatever its place and arguments: no error, no effect on the layout.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 /std:c++17 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /std:c++17 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /std:c++20 -Xclang -verify=cl,cl20 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /std:c++17 /wd5030 -Xclang -verify=none -- %s
// When clang is announced, and without the cl rules: clang's own.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -DSTD -verify=none %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -DSTD -verify=none %s

// none-no-diagnostics

#ifdef STD
#if !__has_cpp_attribute(gnu::unused) || !__has_cpp_attribute(clang::lifetimebound)
#error clang has them
#endif
#elif __has_cpp_attribute(gnu::unused) || __has_cpp_attribute(clang::lifetimebound)
#error cl has none of them
#endif

[[gnu::unused]] int a1, a1b; // cl-warning {{unknown attribute 'gnu::unused' ignored}}
[[gnu::unused]] int a2;
[[clang::noinline]] void a3(); // cl-warning {{unknown attribute 'clang::noinline' ignored}}
struct S { [[gnu::packed]] int a; }; // cl-warning {{unknown attribute 'gnu::packed' ignored}}
void a4([[gnu::nonnull]] int *p); // cl-warning {{unknown attribute 'gnu::nonnull' ignored}}
void a5(int i) {
  switch (i) {
  case 1:
    i = 2;
    [[clang::fallthrough]]; // cl-warning {{unknown attribute 'clang::fallthrough' ignored}}
  case 2:
    break;
  }
}
struct [[gnu::aligned(4)]] A { int a; }; // cl-warning {{unknown attribute 'gnu::aligned' ignored}}
#pragma warning(push)
#pragma warning(disable : 5030)
[[gnu::hot]] void c1();
#pragma warning(pop)
[[gnu::hot]] void c2();
#ifndef STD
// Elsewhere errors.
struct [[clang::musttail]] S1 { int a; }; // cl-warning {{unknown attribute 'clang::musttail' ignored}}
void d1() { [[clang::trivial_abi]] return; } // cl-warning {{unknown attribute 'clang::trivial_abi' ignored}}
void d2() { [[clang::fallthrough]]; [[gnu::aligned(16)]]; }
[[gnu::format(1 2 3)]] void d3(); // cl-warning {{unknown attribute 'gnu::format' ignored}}
[[gnu::visibility]] void d4(); // cl-warning {{unknown attribute 'gnu::visibility' ignored}}
[[clang::annotate(undefined_name)]] int d5; // cl-warning {{unknown attribute 'clang::annotate' ignored}}
[[clang::lifetimebound]] int d6; // cl-warning {{unknown attribute 'clang::lifetimebound' ignored}}
void d7() [[clang::annotate_type]]; // cl-warning {{unknown attribute 'clang::annotate_type' ignored}}
using D8 [[gnu::vector_size(3)]] = int; // cl-warning {{unknown attribute 'gnu::vector_size' ignored}}
[[gnu::weak]] static int d9; // cl-warning {{unknown attribute 'gnu::weak' ignored}}
[[clang::no_sanitize(1, 2)]] void d10(); // cl-warning {{unknown attribute 'clang::no_sanitize' ignored}}
int d11() [[gnu::pure]]; // cl-warning {{unknown attribute 'gnu::pure' ignored}}
struct [[gnu::packed]] P { char c; int i; };
static_assert(sizeof(P) == 8, "");
struct [[gnu::aligned(64)]] L { int i; };
static_assert(sizeof(L) == 4, "");

[[foo::bar]] int b1; // cl-warning {{unknown attribute 'foo::bar' ignored}}
[[foo::bar]] int b2;
[[zot]] int b3; // cl-warning {{unknown attribute 'zot' ignored}} cl20-warning {{all unscoped attribute names are reserved}}
[[zot]] int b4;
#endif
