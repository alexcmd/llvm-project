// CL-C4056: cl 19.44 (observed, x64 and x86) warns C4056 "overflow in
// floating-point constant arithmetic" (level 2) in C++ when a floating
// constant is converted, implicitly or by a cast, to an integer type (not
// bool) and its value is outside (-2^64/10, 2^64). The _mm_prefetch hint
// takes a value outside 64 bits modulo 2^64 for C4556 (MM-PREFETCH-HINT).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -Wno-literal-conversion -fsyntax-only -verify=c4056,r64 %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -Wno-literal-conversion -fsyntax-only -verify=c4056,r32 %s
// Without the cl rules: no C4056 (C4556 is the Microsoft target's).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -Wno-literal-conversion -fsyntax-only -verify=r64 %s
// Levels: C4056 is level 2 (silent at /W1); /wd4056 turns it off.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W1 /wd4556 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W2 /wd4556 /wd4244 -Xclang -verify=c4056 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /wd4556 /wd4056 /wd4244 -Xclang -verify=none -- %s

// cl reports C4244 next to it.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /Zs /W2 -- %s 2>&1 | FileCheck --check-prefix=BOTH %s
// BOTH-DAG: warning: conversion from 'double' to 'short', possible loss of data [-Wmicrosoft-float-int-conversion-loss]
// BOTH-DAG: warning: overflow in floating-point constant arithmetic

// none-no-diagnostics

int a1 = 1e19;
int a2 = -1e19;      // c4056-warning {{overflow in floating-point constant arithmetic}}
int a3 = 1.8e19;
int a4 = 1.9e19;     // c4056-warning {{overflow in floating-point constant arithmetic}}
unsigned long long a5 = 1.9e19; // c4056-warning {{overflow in floating-point constant arithmetic}}
unsigned long long a6 = 1.8e19;
long long a7 = -9.3e18; // c4056-warning {{overflow in floating-point constant arithmetic}}
long long a7b = -9.2e18; // c4056-warning {{overflow in floating-point constant arithmetic}}
long long a7c = -1.8e18;
long long a7d = -1844674407370955008.0;
long long a7e = -1844674407370955264.0; // c4056-warning {{overflow in floating-point constant arithmetic}}
unsigned long long a7f = 18446744073709549568.0;
unsigned long long a7g = 18446744073709551616.0; // c4056-warning {{overflow in floating-point constant arithmetic}}
unsigned a7h = -1.5;
short a8 = 1e30;     // c4056-warning {{overflow in floating-point constant arithmetic}}
bool a9 = 1e30;
int a10 = 1e30f;     // c4056-warning {{overflow in floating-point constant arithmetic}}
constexpr double D = 1e30;
int a11 = D;         // c4056-warning {{overflow in floating-point constant arithmetic}}
int a12 = D + 1;     // c4056-warning {{overflow in floating-point constant arithmetic}}
char a13 = (char)1e30; // c4056-warning {{overflow in floating-point constant arithmetic}}
int a14 = static_cast<int>(1e30); // c4056-warning {{overflow in floating-point constant arithmetic}}
int a15 = int(1e30); // c4056-warning {{overflow in floating-point constant arithmetic}}
void h(int);
void k() {
  h(1e30);           // c4056-warning {{overflow in floating-point constant arithmetic}}
  h(1e19);
}

extern "C" void _mm_prefetch(char const *, int);
void f0(const char *p) { _mm_prefetch(p, 1e30); }   // c4056-warning {{overflow in floating-point constant arithmetic}} r64-warning {{value of intrinsic immediate argument '5076964154930102272' is out of range '0 - 7'}} r32-warning {{value of intrinsic immediate argument '5076964154930102272' is out of range '0 - 4'}}
void f1(const char *p) { _mm_prefetch(p, 1e19); }   // r64-warning {{value of intrinsic immediate argument '-8446744073709551616' is out of range '0 - 7'}} r32-warning {{'-8446744073709551616' is out of range '0 - 4'}}
void f2(const char *p) { _mm_prefetch(p, 9.3e18); } // r64-warning {{value of intrinsic immediate argument '-9146744073709551616' is out of range '0 - 7'}} r32-warning {{'-9146744073709551616' is out of range '0 - 4'}}
void f3(const char *p) { _mm_prefetch(p, 1e20); }   // c4056-warning {{overflow in floating-point constant arithmetic}} r64-warning {{value of intrinsic immediate argument '7766279631452241920' is out of range '0 - 7'}} r32-warning {{'7766279631452241920' is out of range '0 - 4'}}
void f4(const char *p) { _mm_prefetch(p, 1e300); }  // c4056-warning {{overflow in floating-point constant arithmetic}}
void f5(const char *p) { _mm_prefetch(p, -1e30); }  // c4056-warning {{overflow in floating-point constant arithmetic}} r64-warning {{value of intrinsic immediate argument '-5076964154930102272' is out of range '0 - 7'}} r32-warning {{'-5076964154930102272' is out of range '0 - 4'}}
void f6(const char *p) { _mm_prefetch(p, -1e19); }  // c4056-warning {{overflow in floating-point constant arithmetic}} r64-warning {{value of intrinsic immediate argument '8446744073709551616' is out of range '0 - 7'}} r32-warning {{'8446744073709551616' is out of range '0 - 4'}}
void f7(const char *p) { _mm_prefetch(p, 1e30f); }  // c4056-warning {{overflow in floating-point constant arithmetic}}
void f8(const char *p) { _mm_prefetch(p, 1.8e19); } // r64-warning {{value of intrinsic immediate argument '-446744073709551616' is out of range '0 - 7'}} r32-warning {{'-446744073709551616' is out of range '0 - 4'}}
