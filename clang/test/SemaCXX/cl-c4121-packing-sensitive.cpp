// CL-C4121: cl 19.44 (observed, x64 and x86, C and C++) warns C4121
// "alignment of a member was sensitive to packing" (level 4) once per member,
// at the member, when pack lowered the member's alignment below its type's
// and the member had to be aligned (see checkCLPackingSensitive). The
// expected lines are cl's own output for this file.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=cl,cl64,c4324 %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=cl,cl32,c4324 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -x c -fsyntax-only -verify=cl,cl64 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fno-ms-cl-rules -std=c++17 -fsyntax-only -verify=none %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W3 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /wd4324 -Xclang -verify=cl,cl64 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /wd4121 /wd4324 -Xclang -verify=none -- %s

// none-no-diagnostics

struct O4 { int x; };
struct O8 { long long x; };
#ifdef __cplusplus
struct B1 { char c; };
struct E {};
struct B4 { int i; };
#endif

#pragma pack(push, 1)
struct P1 { char c; int m; };
#pragma pack(pop)

#pragma pack(push, 2)
struct S2_c_int { char c; int m; };       // cl-warning {{'S2_c_int': alignment of a member was sensitive to packing}}
struct S2_c_short { char c; short m; };
struct S2_c_ll { char c; long long m; };  // cl-warning {{'S2_c_ll': alignment of a member was sensitive to packing}}
struct S2_c_dbl { char c; double m; };    // cl-warning {{'S2_c_dbl': alignment of a member was sensitive to packing}}
struct S2_s_int { short s; int m; };
struct S2_c3_int { char c[3]; int m; };   // cl-warning {{'S2_c3_int': alignment of a member was sensitive to packing}}
struct S2_c_arr { char c; int m[2]; };    // cl-warning {{'S2_c_arr': alignment of a member was sensitive to packing}}
struct S2_int_c { int m; char c; };
struct S2_cs_int { char c; char d; int m; };
struct S2_c_ptr { char c; void *m; };     // cl-warning {{'S2_c_ptr': alignment of a member was sensitive to packing}}
struct S2_inner { char c; struct I2 { int x; } m; };
struct T1 { char c; struct O4 m; };       // cl-warning {{'T1': alignment of a member was sensitive to packing}}
struct T2 { char c[5]; int m; };          // cl-warning {{'T2': alignment of a member was sensitive to packing}}
struct T4 { char c; int m; char d; int n; }; // cl-warning 2 {{'T4': alignment of a member was sensitive to packing}}
struct T7 { short s; char c; int m; };    // cl-warning {{'T7': alignment of a member was sensitive to packing}}
struct M1 {
  char c;
  int m;                                  // cl-warning {{'M1': alignment of a member was sensitive to packing}}
  char d;
  long long n;                            // cl-warning {{'M1': alignment of a member was sensitive to packing}}
};
// Bit-fields: a new storage unit.
struct F1 { char c; int b : 3; int m; };  // cl-warning {{'F1': alignment of a member was sensitive to packing}}
struct F2 { short s; int b : 3; int m; };
struct F3 { char c; int b : 3; char d; int m; }; // cl-warning 2 {{'F3': alignment of a member was sensitive to packing}}
struct F4 { int a : 4; char c; int m; };  // cl-warning {{'F4': alignment of a member was sensitive to packing}}
struct F5 { char c; long long b : 3; };   // cl-warning {{'F5': alignment of a member was sensitive to packing}}
struct T8 { char c; int m : 3; int n : 5; }; // cl-warning {{'T8': alignment of a member was sensitive to packing}}
// Unions: the size so far, rounded to the alignment so far.
union T5 { char c; int m; };              // cl-warning {{'T5': alignment of a member was sensitive to packing}}
union U1 { int m; char c; };
union U4 { char c[3]; int m; };           // cl-warning {{'U4': alignment of a member was sensitive to packing}}
union U6 { char c[2]; int m; };
union U9 { char c; int m : 3; };
union U10 { char c[5]; int m; };          // cl-warning {{'U10': alignment of a member was sensitive to packing}}
union U11 { char c[3]; short s; int m; };
union W1 { short s[3]; char c; int m; };
union W2 { char c[3]; char d; int m; };   // cl-warning {{'W2': alignment of a member was sensitive to packing}}
#ifdef __cplusplus
// Bases do not warn; members after them do.
struct D1 : B1, B4 { };
struct D2 : B1 { B4 b; };                 // cl-warning {{'D2': alignment of a member was sensitive to packing}}
struct D3 : B1 { virtual void f(); int m; }; // cl-warning {{'D3': alignment of a member was sensitive to packing}}
struct D4 : E { char c; int m; };         // cl-warning {{'D4': alignment of a member was sensitive to packing}}
struct T14 { virtual void f(); char c; int m; }; // cl-warning {{'T14': alignment of a member was sensitive to packing}}
template <class T> struct T11 { char c; T m; }; // cl-warning {{'T11<int>': alignment of a member was sensitive to packing}}
T11<int> t11i;
T11<char> t11c;
// A type with an alignment specifier keeps its alignment: C4324, no C4121.
struct alignas(8) A8 { char c[8]; };
struct T6 { char c; A8 m; };              // c4324-warning {{'T6': structure was padded due to alignment specifier}}
#endif
#pragma pack(pop)

#pragma pack(push, 4)
struct S4_c_ll { char c; long long m; };  // cl-warning {{'S4_c_ll': alignment of a member was sensitive to packing}}
struct S4_s_ll { short s; long long m; }; // cl-warning {{'S4_s_ll': alignment of a member was sensitive to packing}}
struct S4_i_ll { int i; long long m; };
struct S4_c_ptr { char c; void *m; };     // cl64-warning {{'S4_c_ptr': alignment of a member was sensitive to packing}}
struct E2 { char c; struct O8 m; };       // cl-warning {{'E2': alignment of a member was sensitive to packing}}
union V1 { char c; long long m; };        // cl-warning {{'V1': alignment of a member was sensitive to packing}}
union V2 { int c; long long m; };
union V4 { char c[8]; long long m; };
union V5 { char c[9]; long long m; };     // cl-warning {{'V5': alignment of a member was sensitive to packing}}
#pragma pack(pop)

#pragma pack(push, 8)
struct S8_c_ll { char c; long long m; };
#pragma pack(pop)
