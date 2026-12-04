// CL-ALIGNAS-UNDERALIGNED (F85): cl 19.44 (observed) reports C4359 for an
// alignas below the required alignment of a static data member's type (a
// class with an alignment specifier, an aligned typedef), on the declaration
// in the class, also at template instantiation; not on an out-of-line
// definition, a member of a plain type, or other variables.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s

struct alignas(16) A16 { int x; }; // cl-warning {{'A16': structure was padded due to alignment specifier}}
typedef __declspec(align(16)) int I16;
struct C {
  alignas(1) static A16 m1; // cl-warning {{'C::m1': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
  alignas(8) static A16 m8; // cl-warning {{'C::m8': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
  alignas(2) static int mi; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
  alignas(4) static I16 mt; // cl-warning {{'C::mt': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'I16' (aka 'int')}}
  alignas(2) static A16 ma[2]; // cl-warning {{'C::ma': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16[2]'}}
  alignas(32) static A16 mbig;
  static A16 m2;
};
alignas(2) A16 C::m2; // std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
alignas(4) A16 g4; // std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
void f() {
  alignas(4) A16 l4; (void)l4; // std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
  alignas(4) static A16 s4; (void)s4; // std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
}
template <class T> struct TC { alignas(2) static T tm; }; // cl-warning {{'TC<A16>::tm': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
TC<A16> tci; // cl-note {{in instantiation of template class 'TC<A16>' requested here}} std-note {{in instantiation of template class 'TC<A16>' requested here}}

static_assert(alignof(decltype(C::m1)) == 16, "");
