// CL-C4324: cl 19.44 (observed, x64 and x86) warns C4324 for a gap before a
// member that has an alignment specifier (on itself, its type, or anywhere in
// its class type) when its alignment differs from the natural one of its type,
// and for tail padding made by the record's own specifier. Under #pragma pack
// an alignas below the natural alignment raises the member like
// __declspec(align(n)) and becomes the record's required alignment.
// Expected sizes and warnings: generated from cl output (F66 matrix).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++17 -fsyntax-only -verify %s

struct alignas(16) A16 { char c; }; // expected-warning {{'A16': structure was padded due to alignment specifier}}

struct c_none_as1_int { char c; alignas(1) int m; };
__pragma(pack(push, 1)) struct O_c_none_as1_int { char c; c_none_as1_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as1_int { char c; c_none_as1_int s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as1_int': structure was padded due to alignment specifier}}
struct c_none_as2_int { char c; alignas(2) int m; };
__pragma(pack(push, 1)) struct O_c_none_as2_int { char c; c_none_as2_int s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_as2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_as2_int { char c; c_none_as2_int s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as2_int': structure was padded due to alignment specifier}}
struct c_none_as4_int { char c; alignas(4) int m; };
__pragma(pack(push, 1)) struct O_c_none_as4_int { char c; c_none_as4_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as4_int { char c; c_none_as4_int s; }; __pragma(pack(pop))
struct c_none_as8_int { char c; alignas(8) int m; }; // expected-warning {{'c_none_as8_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_none_as8_int { char c; c_none_as8_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as8_int { char c; c_none_as8_int s; }; __pragma(pack(pop))
struct c_none_ds2_int { char c; __declspec(align(2)) int m; };
__pragma(pack(push, 1)) struct O_c_none_ds2_int { char c; c_none_ds2_int s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_ds2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_ds2_int { char c; c_none_ds2_int s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_ds2_int': structure was padded due to alignment specifier}}
typedef __declspec(align(2)) int T_c_none_td2_int;
struct c_none_td2_int { char c; T_c_none_td2_int m; };
__pragma(pack(push, 1)) struct O_c_none_td2_int { char c; c_none_td2_int s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_td2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_td2_int { char c; c_none_td2_int s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_td2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct c_1_as1_int { char c; alignas(1) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as1_int { char c; c_1_as1_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as1_int { char c; c_1_as1_int s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as2_int { char c; alignas(2) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as2_int { char c; c_1_as2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as2_int { char c; c_1_as2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as4_int { char c; alignas(4) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as4_int { char c; c_1_as4_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as4_int { char c; c_1_as4_int s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as8_int { char c; alignas(8) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as8_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as8_int { char c; c_1_as8_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as8_int { char c; c_1_as8_int s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_ds2_int { char c; __declspec(align(2)) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_ds2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_ds2_int { char c; c_1_ds2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_ds2_int { char c; c_1_ds2_int s; }; __pragma(pack(pop))
typedef __declspec(align(2)) int T_c_1_td2_int;
__pragma(pack(push, 1)) struct c_1_td2_int { char c; T_c_1_td2_int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_td2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_td2_int { char c; c_1_td2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_td2_int { char c; c_1_td2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as1_int { char c; alignas(1) int m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as1_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as1_int { char c; c_2_as1_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as1_int { char c; c_2_as1_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as2_int { char c; alignas(2) int m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as2_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as2_int { char c; c_2_as2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as2_int { char c; c_2_as2_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as4_int { char c; alignas(4) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_2_as4_int { char c; c_2_as4_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as4_int { char c; c_2_as4_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as8_int { char c; alignas(8) int m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as8_int': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as8_int { char c; c_2_as8_int s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as8_int { char c; c_2_as8_int s; }; __pragma(pack(pop))
struct c_none_as1_ll { char c; alignas(1) long long m; };
__pragma(pack(push, 1)) struct O_c_none_as1_ll { char c; c_none_as1_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as1_ll { char c; c_none_as1_ll s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as1_ll': structure was padded due to alignment specifier}}
struct c_none_as2_ll { char c; alignas(2) long long m; };
__pragma(pack(push, 1)) struct O_c_none_as2_ll { char c; c_none_as2_ll s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_as2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_as2_ll { char c; c_none_as2_ll s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as2_ll': structure was padded due to alignment specifier}}
struct c_none_as4_ll { char c; alignas(4) long long m; };
__pragma(pack(push, 1)) struct O_c_none_as4_ll { char c; c_none_as4_ll s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_as4_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_as4_ll { char c; c_none_as4_ll s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as4_ll': structure was padded due to alignment specifier}}
struct c_none_as8_ll { char c; alignas(8) long long m; };
__pragma(pack(push, 1)) struct O_c_none_as8_ll { char c; c_none_as8_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as8_ll { char c; c_none_as8_ll s; }; __pragma(pack(pop))
struct c_none_ds2_ll { char c; __declspec(align(2)) long long m; };
__pragma(pack(push, 1)) struct O_c_none_ds2_ll { char c; c_none_ds2_ll s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_ds2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_ds2_ll { char c; c_none_ds2_ll s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_ds2_ll': structure was padded due to alignment specifier}}
typedef __declspec(align(2)) long long T_c_none_td2_ll;
struct c_none_td2_ll { char c; T_c_none_td2_ll m; };
__pragma(pack(push, 1)) struct O_c_none_td2_ll { char c; c_none_td2_ll s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_td2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_td2_ll { char c; c_none_td2_ll s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_td2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct c_1_as1_ll { char c; alignas(1) long long m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as1_ll { char c; c_1_as1_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as1_ll { char c; c_1_as1_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as2_ll { char c; alignas(2) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as2_ll { char c; c_1_as2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as2_ll { char c; c_1_as2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as4_ll { char c; alignas(4) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as4_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as4_ll { char c; c_1_as4_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as4_ll { char c; c_1_as4_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as8_ll { char c; alignas(8) long long m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as8_ll { char c; c_1_as8_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as8_ll { char c; c_1_as8_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_ds2_ll { char c; __declspec(align(2)) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_1_ds2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_ds2_ll { char c; c_1_ds2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_ds2_ll { char c; c_1_ds2_ll s; }; __pragma(pack(pop))
typedef __declspec(align(2)) long long T_c_1_td2_ll;
__pragma(pack(push, 1)) struct c_1_td2_ll { char c; T_c_1_td2_ll m; }; __pragma(pack(pop)) // expected-warning {{'c_1_td2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_td2_ll { char c; c_1_td2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_td2_ll { char c; c_1_td2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as1_ll { char c; alignas(1) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as1_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as1_ll { char c; c_2_as1_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as1_ll { char c; c_2_as1_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as2_ll { char c; alignas(2) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as2_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as2_ll { char c; c_2_as2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as2_ll { char c; c_2_as2_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as4_ll { char c; alignas(4) long long m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as4_ll': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as4_ll { char c; c_2_as4_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as4_ll { char c; c_2_as4_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as8_ll { char c; alignas(8) long long m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_2_as8_ll { char c; c_2_as8_ll s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as8_ll { char c; c_2_as8_ll s; }; __pragma(pack(pop))
struct c_none_as1_bf { char c; int b : 3; alignas(1) int m; };
__pragma(pack(push, 1)) struct O_c_none_as1_bf { char c; c_none_as1_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as1_bf { char c; c_none_as1_bf s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as1_bf': structure was padded due to alignment specifier}}
struct c_none_as2_bf { char c; int b : 3; alignas(2) int m; };
__pragma(pack(push, 1)) struct O_c_none_as2_bf { char c; c_none_as2_bf s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_as2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_as2_bf { char c; c_none_as2_bf s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_as2_bf': structure was padded due to alignment specifier}}
struct c_none_as4_bf { char c; int b : 3; alignas(4) int m; };
__pragma(pack(push, 1)) struct O_c_none_as4_bf { char c; c_none_as4_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as4_bf { char c; c_none_as4_bf s; }; __pragma(pack(pop))
struct c_none_as8_bf { char c; int b : 3; alignas(8) int m; };
__pragma(pack(push, 1)) struct O_c_none_as8_bf { char c; c_none_as8_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as8_bf { char c; c_none_as8_bf s; }; __pragma(pack(pop))
struct c_none_ds2_bf { char c; int b : 3; __declspec(align(2)) int m; };
__pragma(pack(push, 1)) struct O_c_none_ds2_bf { char c; c_none_ds2_bf s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_ds2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_ds2_bf { char c; c_none_ds2_bf s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_ds2_bf': structure was padded due to alignment specifier}}
typedef __declspec(align(2)) int T_c_none_td2_bf;
struct c_none_td2_bf { char c; int b : 3; T_c_none_td2_bf m; };
__pragma(pack(push, 1)) struct O_c_none_td2_bf { char c; c_none_td2_bf s; }; __pragma(pack(pop)) // expected-warning {{'O_c_none_td2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 2)) struct W_c_none_td2_bf { char c; c_none_td2_bf s; }; __pragma(pack(pop)) // expected-warning {{'W_c_none_td2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct c_1_as1_bf { char c; int b : 3; alignas(1) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as1_bf { char c; c_1_as1_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as1_bf { char c; c_1_as1_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as2_bf { char c; int b : 3; alignas(2) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as2_bf { char c; c_1_as2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as2_bf { char c; c_1_as2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as4_bf { char c; int b : 3; alignas(4) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_1_as4_bf { char c; c_1_as4_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as4_bf { char c; c_1_as4_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as8_bf { char c; int b : 3; alignas(8) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as8_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as8_bf { char c; c_1_as8_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as8_bf { char c; c_1_as8_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_ds2_bf { char c; int b : 3; __declspec(align(2)) int m; }; __pragma(pack(pop)) // expected-warning {{'c_1_ds2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_ds2_bf { char c; c_1_ds2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_ds2_bf { char c; c_1_ds2_bf s; }; __pragma(pack(pop))
typedef __declspec(align(2)) int T_c_1_td2_bf;
__pragma(pack(push, 1)) struct c_1_td2_bf { char c; int b : 3; T_c_1_td2_bf m; }; __pragma(pack(pop)) // expected-warning {{'c_1_td2_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_td2_bf { char c; c_1_td2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_td2_bf { char c; c_1_td2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as1_bf { char c; int b : 3; alignas(1) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_2_as1_bf { char c; c_2_as1_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as1_bf { char c; c_2_as1_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as2_bf { char c; int b : 3; alignas(2) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_2_as2_bf { char c; c_2_as2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as2_bf { char c; c_2_as2_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as4_bf { char c; int b : 3; alignas(4) int m; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct O_c_2_as4_bf { char c; c_2_as4_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as4_bf { char c; c_2_as4_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct c_2_as8_bf { char c; int b : 3; alignas(8) int m; }; __pragma(pack(pop)) // expected-warning {{'c_2_as8_bf': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_2_as8_bf { char c; c_2_as8_bf s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_2_as8_bf { char c; c_2_as8_bf s; }; __pragma(pack(pop))
struct c_none_as2_char { char c; alignas(2) char m; }; // expected-warning {{'c_none_as2_char': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_none_as2_char { char c; c_none_as2_char s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as2_char { char c; c_none_as2_char s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as4_char { char c; alignas(4) char m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as4_char': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_as4_char { char c; c_1_as4_char s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as4_char { char c; c_1_as4_char s; }; __pragma(pack(pop))
struct c_none_none_a16 { char c; A16 m; }; // expected-warning {{'c_none_none_a16': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_none_none_a16 { char c; c_none_none_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_none_a16 { char c; c_none_none_a16 s; }; __pragma(pack(pop))
struct c_none_as2_a16 { char c; alignas(2) A16 m; }; // expected-warning {{'c_none_as2_a16': structure was padded due to alignment specifier}} expected-warning {{'c_none_as2_a16::m': Alignment specifier is less than actual alignment (16), and will be ignored.}}
__pragma(pack(push, 1)) struct O_c_none_as2_a16 { char c; c_none_as2_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_as2_a16 { char c; c_none_as2_a16 s; }; __pragma(pack(pop))
typedef __declspec(align(2)) A16 T_c_none_td2_a16;
struct c_none_td2_a16 { char c; T_c_none_td2_a16 m; }; // expected-warning {{'c_none_td2_a16': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_none_td2_a16 { char c; c_none_td2_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_none_td2_a16 { char c; c_none_td2_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_none_a16 { char c; A16 m; }; __pragma(pack(pop)) // expected-warning {{'c_1_none_a16': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_none_a16 { char c; c_1_none_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_none_a16 { char c; c_1_none_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 1)) struct c_1_as2_a16 { char c; alignas(2) A16 m; }; __pragma(pack(pop)) // expected-warning {{'c_1_as2_a16': structure was padded due to alignment specifier}} expected-warning {{'c_1_as2_a16::m': Alignment specifier is less than actual alignment (16), and will be ignored.}}
__pragma(pack(push, 1)) struct O_c_1_as2_a16 { char c; c_1_as2_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_as2_a16 { char c; c_1_as2_a16 s; }; __pragma(pack(pop))
typedef __declspec(align(2)) A16 T_c_1_td2_a16;
__pragma(pack(push, 1)) struct c_1_td2_a16 { char c; T_c_1_td2_a16 m; }; __pragma(pack(pop)) // expected-warning {{'c_1_td2_a16': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct O_c_1_td2_a16 { char c; c_1_td2_a16 s; }; __pragma(pack(pop))
__pragma(pack(push, 2)) struct W_c_1_td2_a16 { char c; c_1_td2_a16 s; }; __pragma(pack(pop))

// Review cases (F66 S2) and unions.
__pragma(pack(push, 1)) struct P { char c; alignas(2) int x; }; __pragma(pack(pop)) // expected-warning {{'P': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) struct Q { char c; alignas(2) long long y; }; __pragma(pack(pop)) // expected-warning {{'Q': structure was padded due to alignment specifier}}
struct alignas(32) A32 { char c; }; // expected-warning {{'A32': structure was padded due to alignment specifier}}
struct B { char c; A32 a; }; // expected-warning {{'B': structure was padded due to alignment specifier}}
struct HB { B b; };
struct HBO { char c; HB h; };
typedef __declspec(align(16)) int I16;
struct T { char c; I16 i; }; // expected-warning {{'T': structure was padded due to alignment specifier}}
struct BF { char c; int b : 3; alignas(8) int m; };
__pragma(pack(push, 1)) struct L8 { char c; alignas(8) long long y; }; __pragma(pack(pop))
union U1 { char c; alignas(32) int x; }; // expected-warning {{'U1': structure was padded due to alignment specifier}}
union U2 { char c[32]; alignas(32) int x; };
union U4 { char c[5]; alignas(8) int x; }; // expected-warning {{'U4': structure was padded due to alignment specifier}}
union U6 { char c; alignas(2) int x; };
union U8 { long long i; alignas(8) int x; };
__pragma(pack(push, 1)) union U11 { char c; alignas(2) int x; }; __pragma(pack(pop)) // expected-warning {{'U11': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) union U16 { char c; alignas(2) short x; }; __pragma(pack(pop))
__pragma(pack(push, 1)) union U17 { char c[4]; alignas(2) int x; }; __pragma(pack(pop))
__pragma(pack(push, 2)) union U19 { char c; alignas(1) int x; }; __pragma(pack(pop)) // expected-warning {{'U19': structure was padded due to alignment specifier}}
__pragma(pack(push, 1)) union U21 { char c[6]; alignas(2) int x; }; __pragma(pack(pop))
__pragma(pack(push, 1)) union U22 { char c[5]; alignas(2) int x; }; __pragma(pack(pop)) // expected-warning {{'U22': structure was padded due to alignment specifier}}
union U26 { int c[2]; alignas(8) int x; };
union U29 { char c[7]; alignas(8) char x; }; // expected-warning {{'U29': structure was padded due to alignment specifier}}
union alignas(16) U5 { char c; }; // expected-warning {{'U5': structure was padded due to alignment specifier}}
union U14 { char c; A16 a; }; // expected-warning {{'U14': structure was padded due to alignment specifier}}
union U15 { char c[16]; A16 a; };

static_assert(sizeof(P) == 6 && __builtin_offsetof(P, x) == 2 && sizeof(Q) == 10 && __builtin_offsetof(Q, y) == 2, "");
static_assert(sizeof(B) == 64 && sizeof(HBO) == 96 && sizeof(T) == 32 && sizeof(BF) == 16 && sizeof(L8) == 16, "");
static_assert(sizeof(U11) == 4 && alignof(U11) == 2 && sizeof(U21) == 6 && sizeof(U22) == 6 && sizeof(U19) == 4, "");

static_assert(sizeof(c_none_as1_int) == 8 && alignof(c_none_as1_int) == 4 && __builtin_offsetof(c_none_as1_int, m) == 4, "");
static_assert(sizeof(O_c_none_as1_int) == 9 && __builtin_offsetof(O_c_none_as1_int, s) == 1 && sizeof(W_c_none_as1_int) == 10 && __builtin_offsetof(W_c_none_as1_int, s) == 2, "");
static_assert(sizeof(c_none_as2_int) == 8 && alignof(c_none_as2_int) == 4 && __builtin_offsetof(c_none_as2_int, m) == 4, "");
static_assert(sizeof(O_c_none_as2_int) == 10 && __builtin_offsetof(O_c_none_as2_int, s) == 2 && sizeof(W_c_none_as2_int) == 10 && __builtin_offsetof(W_c_none_as2_int, s) == 2, "");
static_assert(sizeof(c_none_as4_int) == 8 && alignof(c_none_as4_int) == 4 && __builtin_offsetof(c_none_as4_int, m) == 4, "");
static_assert(sizeof(O_c_none_as4_int) == 12 && __builtin_offsetof(O_c_none_as4_int, s) == 4 && sizeof(W_c_none_as4_int) == 12 && __builtin_offsetof(W_c_none_as4_int, s) == 4, "");
static_assert(sizeof(c_none_as8_int) == 16 && alignof(c_none_as8_int) == 8 && __builtin_offsetof(c_none_as8_int, m) == 8, "");
static_assert(sizeof(O_c_none_as8_int) == 24 && __builtin_offsetof(O_c_none_as8_int, s) == 8 && sizeof(W_c_none_as8_int) == 24 && __builtin_offsetof(W_c_none_as8_int, s) == 8, "");
static_assert(sizeof(c_none_ds2_int) == 8 && alignof(c_none_ds2_int) == 4 && __builtin_offsetof(c_none_ds2_int, m) == 4, "");
static_assert(sizeof(O_c_none_ds2_int) == 10 && __builtin_offsetof(O_c_none_ds2_int, s) == 2 && sizeof(W_c_none_ds2_int) == 10 && __builtin_offsetof(W_c_none_ds2_int, s) == 2, "");
static_assert(sizeof(c_none_td2_int) == 8 && alignof(c_none_td2_int) == 4 && __builtin_offsetof(c_none_td2_int, m) == 4, "");
static_assert(sizeof(O_c_none_td2_int) == 10 && __builtin_offsetof(O_c_none_td2_int, s) == 2 && sizeof(W_c_none_td2_int) == 10 && __builtin_offsetof(W_c_none_td2_int, s) == 2, "");
static_assert(sizeof(c_1_as1_int) == 5 && alignof(c_1_as1_int) == 1 && __builtin_offsetof(c_1_as1_int, m) == 1, "");
static_assert(sizeof(O_c_1_as1_int) == 6 && __builtin_offsetof(O_c_1_as1_int, s) == 1 && sizeof(W_c_1_as1_int) == 6 && __builtin_offsetof(W_c_1_as1_int, s) == 1, "");
static_assert(sizeof(c_1_as2_int) == 6 && alignof(c_1_as2_int) == 2 && __builtin_offsetof(c_1_as2_int, m) == 2, "");
static_assert(sizeof(O_c_1_as2_int) == 8 && __builtin_offsetof(O_c_1_as2_int, s) == 2 && sizeof(W_c_1_as2_int) == 8 && __builtin_offsetof(W_c_1_as2_int, s) == 2, "");
static_assert(sizeof(c_1_as4_int) == 8 && alignof(c_1_as4_int) == 4 && __builtin_offsetof(c_1_as4_int, m) == 4, "");
static_assert(sizeof(O_c_1_as4_int) == 12 && __builtin_offsetof(O_c_1_as4_int, s) == 4 && sizeof(W_c_1_as4_int) == 12 && __builtin_offsetof(W_c_1_as4_int, s) == 4, "");
static_assert(sizeof(c_1_as8_int) == 16 && alignof(c_1_as8_int) == 8 && __builtin_offsetof(c_1_as8_int, m) == 8, "");
static_assert(sizeof(O_c_1_as8_int) == 24 && __builtin_offsetof(O_c_1_as8_int, s) == 8 && sizeof(W_c_1_as8_int) == 24 && __builtin_offsetof(W_c_1_as8_int, s) == 8, "");
static_assert(sizeof(c_1_ds2_int) == 6 && alignof(c_1_ds2_int) == 2 && __builtin_offsetof(c_1_ds2_int, m) == 2, "");
static_assert(sizeof(O_c_1_ds2_int) == 8 && __builtin_offsetof(O_c_1_ds2_int, s) == 2 && sizeof(W_c_1_ds2_int) == 8 && __builtin_offsetof(W_c_1_ds2_int, s) == 2, "");
static_assert(sizeof(c_1_td2_int) == 6 && alignof(c_1_td2_int) == 2 && __builtin_offsetof(c_1_td2_int, m) == 2, "");
static_assert(sizeof(O_c_1_td2_int) == 8 && __builtin_offsetof(O_c_1_td2_int, s) == 2 && sizeof(W_c_1_td2_int) == 8 && __builtin_offsetof(W_c_1_td2_int, s) == 2, "");
static_assert(sizeof(c_2_as1_int) == 6 && alignof(c_2_as1_int) == 2 && __builtin_offsetof(c_2_as1_int, m) == 2, "");
static_assert(sizeof(O_c_2_as1_int) == 7 && __builtin_offsetof(O_c_2_as1_int, s) == 1 && sizeof(W_c_2_as1_int) == 8 && __builtin_offsetof(W_c_2_as1_int, s) == 2, "");
static_assert(sizeof(c_2_as2_int) == 6 && alignof(c_2_as2_int) == 2 && __builtin_offsetof(c_2_as2_int, m) == 2, "");
static_assert(sizeof(O_c_2_as2_int) == 8 && __builtin_offsetof(O_c_2_as2_int, s) == 2 && sizeof(W_c_2_as2_int) == 8 && __builtin_offsetof(W_c_2_as2_int, s) == 2, "");
static_assert(sizeof(c_2_as4_int) == 8 && alignof(c_2_as4_int) == 4 && __builtin_offsetof(c_2_as4_int, m) == 4, "");
static_assert(sizeof(O_c_2_as4_int) == 12 && __builtin_offsetof(O_c_2_as4_int, s) == 4 && sizeof(W_c_2_as4_int) == 12 && __builtin_offsetof(W_c_2_as4_int, s) == 4, "");
static_assert(sizeof(c_2_as8_int) == 16 && alignof(c_2_as8_int) == 8 && __builtin_offsetof(c_2_as8_int, m) == 8, "");
static_assert(sizeof(O_c_2_as8_int) == 24 && __builtin_offsetof(O_c_2_as8_int, s) == 8 && sizeof(W_c_2_as8_int) == 24 && __builtin_offsetof(W_c_2_as8_int, s) == 8, "");
static_assert(sizeof(c_none_as1_ll) == 16 && alignof(c_none_as1_ll) == 8 && __builtin_offsetof(c_none_as1_ll, m) == 8, "");
static_assert(sizeof(O_c_none_as1_ll) == 17 && __builtin_offsetof(O_c_none_as1_ll, s) == 1 && sizeof(W_c_none_as1_ll) == 18 && __builtin_offsetof(W_c_none_as1_ll, s) == 2, "");
static_assert(sizeof(c_none_as2_ll) == 16 && alignof(c_none_as2_ll) == 8 && __builtin_offsetof(c_none_as2_ll, m) == 8, "");
static_assert(sizeof(O_c_none_as2_ll) == 18 && __builtin_offsetof(O_c_none_as2_ll, s) == 2 && sizeof(W_c_none_as2_ll) == 18 && __builtin_offsetof(W_c_none_as2_ll, s) == 2, "");
static_assert(sizeof(c_none_as4_ll) == 16 && alignof(c_none_as4_ll) == 8 && __builtin_offsetof(c_none_as4_ll, m) == 8, "");
static_assert(sizeof(O_c_none_as4_ll) == 20 && __builtin_offsetof(O_c_none_as4_ll, s) == 4 && sizeof(W_c_none_as4_ll) == 20 && __builtin_offsetof(W_c_none_as4_ll, s) == 4, "");
static_assert(sizeof(c_none_as8_ll) == 16 && alignof(c_none_as8_ll) == 8 && __builtin_offsetof(c_none_as8_ll, m) == 8, "");
static_assert(sizeof(O_c_none_as8_ll) == 24 && __builtin_offsetof(O_c_none_as8_ll, s) == 8 && sizeof(W_c_none_as8_ll) == 24 && __builtin_offsetof(W_c_none_as8_ll, s) == 8, "");
static_assert(sizeof(c_none_ds2_ll) == 16 && alignof(c_none_ds2_ll) == 8 && __builtin_offsetof(c_none_ds2_ll, m) == 8, "");
static_assert(sizeof(O_c_none_ds2_ll) == 18 && __builtin_offsetof(O_c_none_ds2_ll, s) == 2 && sizeof(W_c_none_ds2_ll) == 18 && __builtin_offsetof(W_c_none_ds2_ll, s) == 2, "");
static_assert(sizeof(c_none_td2_ll) == 16 && alignof(c_none_td2_ll) == 8 && __builtin_offsetof(c_none_td2_ll, m) == 8, "");
static_assert(sizeof(O_c_none_td2_ll) == 18 && __builtin_offsetof(O_c_none_td2_ll, s) == 2 && sizeof(W_c_none_td2_ll) == 18 && __builtin_offsetof(W_c_none_td2_ll, s) == 2, "");
static_assert(sizeof(c_1_as1_ll) == 9 && alignof(c_1_as1_ll) == 1 && __builtin_offsetof(c_1_as1_ll, m) == 1, "");
static_assert(sizeof(O_c_1_as1_ll) == 10 && __builtin_offsetof(O_c_1_as1_ll, s) == 1 && sizeof(W_c_1_as1_ll) == 10 && __builtin_offsetof(W_c_1_as1_ll, s) == 1, "");
static_assert(sizeof(c_1_as2_ll) == 10 && alignof(c_1_as2_ll) == 2 && __builtin_offsetof(c_1_as2_ll, m) == 2, "");
static_assert(sizeof(O_c_1_as2_ll) == 12 && __builtin_offsetof(O_c_1_as2_ll, s) == 2 && sizeof(W_c_1_as2_ll) == 12 && __builtin_offsetof(W_c_1_as2_ll, s) == 2, "");
static_assert(sizeof(c_1_as4_ll) == 12 && alignof(c_1_as4_ll) == 4 && __builtin_offsetof(c_1_as4_ll, m) == 4, "");
static_assert(sizeof(O_c_1_as4_ll) == 16 && __builtin_offsetof(O_c_1_as4_ll, s) == 4 && sizeof(W_c_1_as4_ll) == 16 && __builtin_offsetof(W_c_1_as4_ll, s) == 4, "");
static_assert(sizeof(c_1_as8_ll) == 16 && alignof(c_1_as8_ll) == 8 && __builtin_offsetof(c_1_as8_ll, m) == 8, "");
static_assert(sizeof(O_c_1_as8_ll) == 24 && __builtin_offsetof(O_c_1_as8_ll, s) == 8 && sizeof(W_c_1_as8_ll) == 24 && __builtin_offsetof(W_c_1_as8_ll, s) == 8, "");
static_assert(sizeof(c_1_ds2_ll) == 10 && alignof(c_1_ds2_ll) == 2 && __builtin_offsetof(c_1_ds2_ll, m) == 2, "");
static_assert(sizeof(O_c_1_ds2_ll) == 12 && __builtin_offsetof(O_c_1_ds2_ll, s) == 2 && sizeof(W_c_1_ds2_ll) == 12 && __builtin_offsetof(W_c_1_ds2_ll, s) == 2, "");
static_assert(sizeof(c_1_td2_ll) == 10 && alignof(c_1_td2_ll) == 2 && __builtin_offsetof(c_1_td2_ll, m) == 2, "");
static_assert(sizeof(O_c_1_td2_ll) == 12 && __builtin_offsetof(O_c_1_td2_ll, s) == 2 && sizeof(W_c_1_td2_ll) == 12 && __builtin_offsetof(W_c_1_td2_ll, s) == 2, "");
static_assert(sizeof(c_2_as1_ll) == 10 && alignof(c_2_as1_ll) == 2 && __builtin_offsetof(c_2_as1_ll, m) == 2, "");
static_assert(sizeof(O_c_2_as1_ll) == 11 && __builtin_offsetof(O_c_2_as1_ll, s) == 1 && sizeof(W_c_2_as1_ll) == 12 && __builtin_offsetof(W_c_2_as1_ll, s) == 2, "");
static_assert(sizeof(c_2_as2_ll) == 10 && alignof(c_2_as2_ll) == 2 && __builtin_offsetof(c_2_as2_ll, m) == 2, "");
static_assert(sizeof(O_c_2_as2_ll) == 12 && __builtin_offsetof(O_c_2_as2_ll, s) == 2 && sizeof(W_c_2_as2_ll) == 12 && __builtin_offsetof(W_c_2_as2_ll, s) == 2, "");
static_assert(sizeof(c_2_as4_ll) == 12 && alignof(c_2_as4_ll) == 4 && __builtin_offsetof(c_2_as4_ll, m) == 4, "");
static_assert(sizeof(O_c_2_as4_ll) == 16 && __builtin_offsetof(O_c_2_as4_ll, s) == 4 && sizeof(W_c_2_as4_ll) == 16 && __builtin_offsetof(W_c_2_as4_ll, s) == 4, "");
static_assert(sizeof(c_2_as8_ll) == 16 && alignof(c_2_as8_ll) == 8 && __builtin_offsetof(c_2_as8_ll, m) == 8, "");
static_assert(sizeof(O_c_2_as8_ll) == 24 && __builtin_offsetof(O_c_2_as8_ll, s) == 8 && sizeof(W_c_2_as8_ll) == 24 && __builtin_offsetof(W_c_2_as8_ll, s) == 8, "");
static_assert(sizeof(c_none_as1_bf) == 12 && alignof(c_none_as1_bf) == 4 && __builtin_offsetof(c_none_as1_bf, m) == 8, "");
static_assert(sizeof(O_c_none_as1_bf) == 13 && __builtin_offsetof(O_c_none_as1_bf, s) == 1 && sizeof(W_c_none_as1_bf) == 14 && __builtin_offsetof(W_c_none_as1_bf, s) == 2, "");
static_assert(sizeof(c_none_as2_bf) == 12 && alignof(c_none_as2_bf) == 4 && __builtin_offsetof(c_none_as2_bf, m) == 8, "");
static_assert(sizeof(O_c_none_as2_bf) == 14 && __builtin_offsetof(O_c_none_as2_bf, s) == 2 && sizeof(W_c_none_as2_bf) == 14 && __builtin_offsetof(W_c_none_as2_bf, s) == 2, "");
static_assert(sizeof(c_none_as4_bf) == 12 && alignof(c_none_as4_bf) == 4 && __builtin_offsetof(c_none_as4_bf, m) == 8, "");
static_assert(sizeof(O_c_none_as4_bf) == 16 && __builtin_offsetof(O_c_none_as4_bf, s) == 4 && sizeof(W_c_none_as4_bf) == 16 && __builtin_offsetof(W_c_none_as4_bf, s) == 4, "");
static_assert(sizeof(c_none_as8_bf) == 16 && alignof(c_none_as8_bf) == 8 && __builtin_offsetof(c_none_as8_bf, m) == 8, "");
static_assert(sizeof(O_c_none_as8_bf) == 24 && __builtin_offsetof(O_c_none_as8_bf, s) == 8 && sizeof(W_c_none_as8_bf) == 24 && __builtin_offsetof(W_c_none_as8_bf, s) == 8, "");
static_assert(sizeof(c_none_ds2_bf) == 12 && alignof(c_none_ds2_bf) == 4 && __builtin_offsetof(c_none_ds2_bf, m) == 8, "");
static_assert(sizeof(O_c_none_ds2_bf) == 14 && __builtin_offsetof(O_c_none_ds2_bf, s) == 2 && sizeof(W_c_none_ds2_bf) == 14 && __builtin_offsetof(W_c_none_ds2_bf, s) == 2, "");
static_assert(sizeof(c_none_td2_bf) == 12 && alignof(c_none_td2_bf) == 4 && __builtin_offsetof(c_none_td2_bf, m) == 8, "");
static_assert(sizeof(O_c_none_td2_bf) == 14 && __builtin_offsetof(O_c_none_td2_bf, s) == 2 && sizeof(W_c_none_td2_bf) == 14 && __builtin_offsetof(W_c_none_td2_bf, s) == 2, "");
static_assert(sizeof(c_1_as1_bf) == 9 && alignof(c_1_as1_bf) == 1 && __builtin_offsetof(c_1_as1_bf, m) == 5, "");
static_assert(sizeof(O_c_1_as1_bf) == 10 && __builtin_offsetof(O_c_1_as1_bf, s) == 1 && sizeof(W_c_1_as1_bf) == 10 && __builtin_offsetof(W_c_1_as1_bf, s) == 1, "");
static_assert(sizeof(c_1_as2_bf) == 10 && alignof(c_1_as2_bf) == 2 && __builtin_offsetof(c_1_as2_bf, m) == 6, "");
static_assert(sizeof(O_c_1_as2_bf) == 12 && __builtin_offsetof(O_c_1_as2_bf, s) == 2 && sizeof(W_c_1_as2_bf) == 12 && __builtin_offsetof(W_c_1_as2_bf, s) == 2, "");
static_assert(sizeof(c_1_as4_bf) == 12 && alignof(c_1_as4_bf) == 4 && __builtin_offsetof(c_1_as4_bf, m) == 8, "");
static_assert(sizeof(O_c_1_as4_bf) == 16 && __builtin_offsetof(O_c_1_as4_bf, s) == 4 && sizeof(W_c_1_as4_bf) == 16 && __builtin_offsetof(W_c_1_as4_bf, s) == 4, "");
static_assert(sizeof(c_1_as8_bf) == 16 && alignof(c_1_as8_bf) == 8 && __builtin_offsetof(c_1_as8_bf, m) == 8, "");
static_assert(sizeof(O_c_1_as8_bf) == 24 && __builtin_offsetof(O_c_1_as8_bf, s) == 8 && sizeof(W_c_1_as8_bf) == 24 && __builtin_offsetof(W_c_1_as8_bf, s) == 8, "");
static_assert(sizeof(c_1_ds2_bf) == 10 && alignof(c_1_ds2_bf) == 2 && __builtin_offsetof(c_1_ds2_bf, m) == 6, "");
static_assert(sizeof(O_c_1_ds2_bf) == 12 && __builtin_offsetof(O_c_1_ds2_bf, s) == 2 && sizeof(W_c_1_ds2_bf) == 12 && __builtin_offsetof(W_c_1_ds2_bf, s) == 2, "");
static_assert(sizeof(c_1_td2_bf) == 10 && alignof(c_1_td2_bf) == 2 && __builtin_offsetof(c_1_td2_bf, m) == 6, "");
static_assert(sizeof(O_c_1_td2_bf) == 12 && __builtin_offsetof(O_c_1_td2_bf, s) == 2 && sizeof(W_c_1_td2_bf) == 12 && __builtin_offsetof(W_c_1_td2_bf, s) == 2, "");
static_assert(sizeof(c_2_as1_bf) == 10 && alignof(c_2_as1_bf) == 2 && __builtin_offsetof(c_2_as1_bf, m) == 6, "");
static_assert(sizeof(O_c_2_as1_bf) == 11 && __builtin_offsetof(O_c_2_as1_bf, s) == 1 && sizeof(W_c_2_as1_bf) == 12 && __builtin_offsetof(W_c_2_as1_bf, s) == 2, "");
static_assert(sizeof(c_2_as2_bf) == 10 && alignof(c_2_as2_bf) == 2 && __builtin_offsetof(c_2_as2_bf, m) == 6, "");
static_assert(sizeof(O_c_2_as2_bf) == 12 && __builtin_offsetof(O_c_2_as2_bf, s) == 2 && sizeof(W_c_2_as2_bf) == 12 && __builtin_offsetof(W_c_2_as2_bf, s) == 2, "");
static_assert(sizeof(c_2_as4_bf) == 12 && alignof(c_2_as4_bf) == 4 && __builtin_offsetof(c_2_as4_bf, m) == 8, "");
static_assert(sizeof(O_c_2_as4_bf) == 16 && __builtin_offsetof(O_c_2_as4_bf, s) == 4 && sizeof(W_c_2_as4_bf) == 16 && __builtin_offsetof(W_c_2_as4_bf, s) == 4, "");
static_assert(sizeof(c_2_as8_bf) == 16 && alignof(c_2_as8_bf) == 8 && __builtin_offsetof(c_2_as8_bf, m) == 8, "");
static_assert(sizeof(O_c_2_as8_bf) == 24 && __builtin_offsetof(O_c_2_as8_bf, s) == 8 && sizeof(W_c_2_as8_bf) == 24 && __builtin_offsetof(W_c_2_as8_bf, s) == 8, "");
static_assert(sizeof(c_none_as2_char) == 4 && alignof(c_none_as2_char) == 2 && __builtin_offsetof(c_none_as2_char, m) == 2, "");
static_assert(sizeof(O_c_none_as2_char) == 6 && __builtin_offsetof(O_c_none_as2_char, s) == 2 && sizeof(W_c_none_as2_char) == 6 && __builtin_offsetof(W_c_none_as2_char, s) == 2, "");
static_assert(sizeof(c_1_as4_char) == 8 && alignof(c_1_as4_char) == 4 && __builtin_offsetof(c_1_as4_char, m) == 4, "");
static_assert(sizeof(O_c_1_as4_char) == 12 && __builtin_offsetof(O_c_1_as4_char, s) == 4 && sizeof(W_c_1_as4_char) == 12 && __builtin_offsetof(W_c_1_as4_char, s) == 4, "");
static_assert(sizeof(c_none_none_a16) == 32 && alignof(c_none_none_a16) == 16 && __builtin_offsetof(c_none_none_a16, m) == 16, "");
static_assert(sizeof(O_c_none_none_a16) == 48 && __builtin_offsetof(O_c_none_none_a16, s) == 16 && sizeof(W_c_none_none_a16) == 48 && __builtin_offsetof(W_c_none_none_a16, s) == 16, "");
static_assert(sizeof(c_none_as2_a16) == 32 && alignof(c_none_as2_a16) == 16 && __builtin_offsetof(c_none_as2_a16, m) == 16, "");
static_assert(sizeof(O_c_none_as2_a16) == 48 && __builtin_offsetof(O_c_none_as2_a16, s) == 16 && sizeof(W_c_none_as2_a16) == 48 && __builtin_offsetof(W_c_none_as2_a16, s) == 16, "");
static_assert(sizeof(c_none_td2_a16) == 32 && alignof(c_none_td2_a16) == 16 && __builtin_offsetof(c_none_td2_a16, m) == 16, "");
static_assert(sizeof(O_c_none_td2_a16) == 48 && __builtin_offsetof(O_c_none_td2_a16, s) == 16 && sizeof(W_c_none_td2_a16) == 48 && __builtin_offsetof(W_c_none_td2_a16, s) == 16, "");
static_assert(sizeof(c_1_none_a16) == 32 && alignof(c_1_none_a16) == 16 && __builtin_offsetof(c_1_none_a16, m) == 16, "");
static_assert(sizeof(O_c_1_none_a16) == 48 && __builtin_offsetof(O_c_1_none_a16, s) == 16 && sizeof(W_c_1_none_a16) == 48 && __builtin_offsetof(W_c_1_none_a16, s) == 16, "");
static_assert(sizeof(c_1_as2_a16) == 32 && alignof(c_1_as2_a16) == 16 && __builtin_offsetof(c_1_as2_a16, m) == 16, "");
static_assert(sizeof(O_c_1_as2_a16) == 48 && __builtin_offsetof(O_c_1_as2_a16, s) == 16 && sizeof(W_c_1_as2_a16) == 48 && __builtin_offsetof(W_c_1_as2_a16, s) == 16, "");
static_assert(sizeof(c_1_td2_a16) == 32 && alignof(c_1_td2_a16) == 16 && __builtin_offsetof(c_1_td2_a16, m) == 16, "");
static_assert(sizeof(O_c_1_td2_a16) == 48 && __builtin_offsetof(O_c_1_td2_a16, s) == 16 && sizeof(W_c_1_td2_a16) == 48 && __builtin_offsetof(W_c_1_td2_a16, s) == 16, "");
