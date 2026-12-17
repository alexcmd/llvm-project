// CL-ATTR-BEFORE-CLASS: attributes before the class-key of a declaration
// without a declarator (the results of cl 19.51).
// RUN: %clang_cl /c /Zs /W4 /std:c++20 -Xclang -verify=cl -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fsyntax-only -DSTD -verify=std %s

#ifdef STD
template <class T> [[deprecated]] struct TD { int a; }; // std-error {{an attribute list cannot appear here}}
struct M { [[deprecated]] struct S { int a; }; }; // std-warning {{attribute 'deprecated' is ignored, place it after "struct"}}
#else
// cl-no-diagnostics below, unless noted.
template <class T> [[deprecated]] struct TD { int a; };
TD<int> Td;
template <class T> [[nodiscard, maybe_unused]] class TN { int a; };
template <class T> [[]] union TU { int a; };
template <class T> [[deprecated]] struct TF;
template <> [[deprecated]] struct TF<int> {};
TF<int> Tf;
template <class T> [[cl::none]] struct TX {}; // cl-warning {{unknown attribute 'cl::none' ignored}}
template [[deprecated]] struct TN<int>; // cl-error {{an attribute list cannot appear here}}
[[deprecated]] struct NS { int a; }; // cl-error {{misplaced attributes; expected attributes here}}

struct M {
  [[deprecated]] struct S { int a; };
  [[maybe_unused]] enum E { e };
  [[deprecated]] friend struct Friend;
  template <class U> [[nodiscard]] struct T {};
  [[cl::other]] struct X {}; // cl-warning {{unknown attribute 'cl::other' ignored}}
  [[nodiscard]] struct N {}; // cl-error {{an attribute list cannot appear here}}
  __declspec(noreturn) struct R {};
};
M::S Ms;

__declspec(deprecated) struct D1 { int a; };
D1 d1;
__declspec(deprecated) enum D2 { d2a }; // cl-note {{'D2' has been explicitly marked deprecated here}}
D2 d2; // cl-warning {{'D2' is deprecated}}
__declspec(noinline) struct D3;
__declspec(noalias) struct D4;
__declspec(restrict) struct D5;
__declspec(safebuffers) struct D6;
__declspec(spectre(nomitigation)) struct D7;
__declspec(guard(nocf)) struct D8;
__declspec(allocator) struct D9;
// C4091.
__declspec(dllexport) struct D10; // cl-warning {{attribute 'dllexport' is ignored}}
__declspec(novtable) struct D11; // cl-warning {{attribute 'novtable' is ignored}}
__declspec(nothrow) struct D12; // cl-warning {{attribute 'nothrow' is ignored}}
__declspec(noreturn) struct D13; // cl-error {{an attribute list cannot appear here}}
__declspec(naked) struct D14; // cl-error {{an attribute list cannot appear here}}
#endif
