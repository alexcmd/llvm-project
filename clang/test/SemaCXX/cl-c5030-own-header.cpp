// CL-C5030: in our own (system) headers, their macros and #pragma clang
// attribute a gnu:: or clang:: attribute is an ordinary one, without C5030.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++17 -fsyntax-only -verify %s

// expected-no-diagnostics

#pragma clang attribute push([[gnu::target("sse4.2")]], apply_to = function)
void pragma();
#pragma clang attribute pop

# 1 "own.h" 1 3
#define OWN [[gnu::aligned(8)]]
struct [[gnu::aligned(8)]] InHeader { double d; };
struct [[gnu::packed]] PackedInHeader { char c; int i; };
# 18 "cl-c5030-own-header.cpp" 2
static_assert(sizeof(PackedInHeader) == 5, "");
struct OWN ByMacro { double d; char c[8]; };
struct OWN ByMacro2 { char c[8]; };
static_assert(alignof(ByMacro2) == 8, "");
