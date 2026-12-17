// A library function that clang declares itself has no module: declared as
// extern "C" in the purview of a module it was "in the global module" after a
// declaration "in module m" (<exception> does it for __fastfail in std.ixx).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fsyntax-only -verify %s
// expected-no-diagnostics
export module m;
extern "C" __declspec(noreturn) void __fastfail(unsigned int);
extern "C" void *memcpy(void *, const void *, decltype(sizeof 0));
export inline void die() { __fastfail(5); }
