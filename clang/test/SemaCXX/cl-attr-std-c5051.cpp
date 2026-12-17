// cl 19.44 (observed): a standard attribute before its /std is C5051 and
// ignored, also in front and as a statement attribute: [[maybe_unused]] and
// [[fallthrough]] before C++17, [[likely]]/[[unlikely]] before C++20,
// [[assume]] before C++23 (cl 19.51).
// [[no_unique_address]] is known but has no effect: C4848 before C++20,
// C7545 off a non-static data member.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++14 -fsyntax-only -Wunused-parameter -verify=c14 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -Wunused-parameter -verify=c17 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -Wunused-parameter -verify=c20 %s

[[maybe_unused]] static int mu; // c14-warning {{attribute [[maybe_unused]] requires at least '/std:c++17'; ignored}}
void par([[maybe_unused]] int x) {} // c14-warning {{attribute [[maybe_unused]] requires at least '/std:c++17'; ignored}} c14-warning {{unused parameter 'x'}}
int sw(int i) {
  switch (i) {
  case 0:
    i++;
    [[fallthrough]]; // c14-warning {{attribute [[fallthrough]] requires at least '/std:c++17'; ignored}}
  case 1:
    return i;
  }
  [[assume(i > 0)]]; // c14-warning {{attribute [[assume]] requires at least '/std:c++23preview'; ignored}} c17-warning {{attribute [[assume]] requires at least '/std:c++23preview'; ignored}} c20-warning {{attribute [[assume]] requires at least '/std:c++23preview'; ignored}}
  if (i) [[likely]] return 1; // c14-warning {{attribute [[likely]] requires at least '/std:c++20'; ignored}} c17-warning {{attribute [[likely]] requires at least '/std:c++20'; ignored}}
  if (i > 1) [[unlikely]] return 2; // c14-warning {{attribute [[unlikely]] requires at least '/std:c++20'; ignored}} c17-warning {{attribute [[unlikely]] requires at least '/std:c++20'; ignored}}
  return 0;
}
int * [[fallthrough]] ft; // c14-warning {{attribute [[fallthrough]] requires at least '/std:c++17'; ignored}} c17-error {{'fallthrough' attribute cannot be applied to a declaration}} c20-error {{'fallthrough' attribute cannot be applied to a declaration}}
struct Q { int ** [[fallthrough]] x(int); int y; }; // c14-warning {{attribute [[fallthrough]] requires at least '/std:c++17'; ignored}} c17-error {{'fallthrough' attribute cannot be applied to a declaration}} c20-error {{'fallthrough' attribute cannot be applied to a declaration}}
auto s = sizeof(int * [[fallthrough]]); // c14-warning {{attribute [[fallthrough]] requires at least '/std:c++17'; ignored}}
using A = int * [[fallthrough]];

struct Empty {};
struct N1 { [[no_unique_address]] int x; }; // c14-warning {{support for attribute [[no_unique_address]] in C++17 and earlier is a vendor extension}} c17-warning {{vendor extension}}
struct N2 { int * [[no_unique_address]] x; }; // c14-warning {{vendor extension}} c17-warning {{vendor extension}}
struct N3 { [[no_unique_address]] Empty e; int x; }; // c14-warning {{vendor extension}} c17-warning {{vendor extension}}
static_assert(sizeof(N3) == 8, "no effect");
[[no_unique_address]] int n4; // c14-error {{attribute [[no_unique_address]] can only be applied to a non-static data member that is not a bit-field}} c17-error {{non-static data member}} c20-error {{non-static data member}}
int * [[no_unique_address]] n5; // c14-error {{non-static data member}} c17-error {{non-static data member}} c20-error {{non-static data member}}
struct N6 { [[msvc::no_unique_address]] Empty e; int x; };
static_assert(sizeof(N6) == 4, "msvc:: has one");
