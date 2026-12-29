// CL-PREDEF-SET: to cl 14.51 __FUNCTION__, __FUNCSIG__ and __FUNCDNAME__ are
// predefined macros: #ifdef and defined() see them inside and outside of a
// function, #define and #undef are ignored (C4117). _Pragma, __pragma and
// __identifier are keywords: #ifdef does not see them and #define is silent.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -Wno-c++23-extensions -Wno-c23-extensions /Zs -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -Wno-c++23-extensions -Wno-c23-extensions /TC /Zs -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo -Wno-c++23-extensions -Wno-c23-extensions /Zs /WX /wd4117 -- %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo -Wno-c++23-extensions -Wno-c23-extensions /Zs /we4117 -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility \
// RUN:   -Wno-c++23-extensions -DIDENTITY -fsyntax-only -verify=identity %s
// identity-no-diagnostics

#ifdef IDENTITY
#if defined(__FUNCTION__) || defined(__FUNCSIG__) || defined(__FUNCDNAME__)
#error macros
#endif
#if !defined(_Pragma) || !defined(__pragma) || !defined(__identifier)
#error no macros
#endif
#else

#if !defined(__FUNCTION__) || !defined __FUNCSIG__ || !defined(__FUNCDNAME__)
#error not defined
#endif
#ifndef __FUNCTION__
#error not defined
#endif
#if 0
#elifdef __FUNCDNAME__
#else
#error not defined
#endif

const char *f(void) {
#ifdef __FUNCSIG__
  return __FUNCSIG__;
#else
#error not defined
#endif
}

#define __FUNCTION__ 1 // cl-warning {{macro name '__FUNCTION__' is reserved, '#define' ignored}}
#undef __FUNCSIG__     // cl-warning {{macro name '__FUNCSIG__' is reserved, '#undef' ignored}}
#ifndef __FUNCSIG__
#error not defined
#endif
const char *g(void) { return "g: " __FUNCTION__; }

#if defined(_Pragma) || defined(__identifier)
#error keywords
#endif
#ifndef __pragma
#define __pragma(x) int from_program;
#endif
__pragma(once)
int *p = &from_program;
#ifndef __pragma
#error a macro of the program
#endif
#undef __pragma
// The keyword is back; #undef of the keyword itself does nothing.
#ifdef __pragma
#error a keyword again
#endif
__pragma(once)
#undef __pragma
__pragma(once)
#define _Pragma(x) int from_program2;
_Pragma("once")
#undef _Pragma
_Pragma("once")
int *p2 = &from_program2;
#define __identifier(x) from_program
#undef __identifier
#undef __identifier
int __identifier(back);
int *p3 = &back;
#pragma push_macro("__pragma")
#define __pragma(x) int bad bad;
#pragma pop_macro("__pragma")
__pragma(once)
#endif
