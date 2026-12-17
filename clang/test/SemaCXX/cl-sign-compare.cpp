// CL-SIGN-COMPARE: cl 19.51 (observed): C4018 (level 3) for < > <= >= and
// C4389 (level 4) for == != go by the types in C++: a value that cannot be
// negative is reported, too. Silent: a constant operand, an int against a
// 64-bit type, an operand cast to int itself from an unsigned type. A bit-field
// is taken as a plain field of its type.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 -Xclang -verify=rel -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Xclang -verify=rel,eq -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /wd4018 -Xclang -verify=eq -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 /wd4389 -Xclang -verify=rel -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Wno-sign-compare -Xclang -verify=none -- %s
// Without the cl rules clang's value ranges decide, as upstream.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -Wsign-compare -verify=std %s

// none-no-diagnostics

typedef unsigned long long size_t;
extern int vi; extern unsigned vu; extern unsigned char vuc; extern long vl;
extern long long vll; extern unsigned long long vull; extern bool vb;
enum E { E0 }; extern E ve;
enum class S8 : unsigned char { A }; extern S8 vs8;
struct B { unsigned u : 5; unsigned short us : 5; unsigned char uc : 5; int n : 4; }; extern B b;
size_t size();

bool r1() { return vi < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool r2() { return vu >= vl; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool r3() { return vull > vll; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool r4() { return (vi & 3) < vu; } // rel-warning {{comparison of integers of different signs}}
bool r5() { return vuc + 1 < vu; } // rel-warning {{comparison of integers of different signs}}
bool r6() { return (vb ? 1 : 2) < vu; } // rel-warning {{comparison of integers of different signs}}
bool r7() { return ve < vu; } // rel-warning {{comparison of integers of different signs}}
bool r8() { return (int)vu + 1 < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool r9() { return (long)vu < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool r10() { return (int)vl < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool b1() { return b.us + 1 < vu; } // rel-warning {{comparison of integers of different signs}}
bool b2() { return (vb ? b.us : 1) < vu; } // rel-warning {{comparison of integers of different signs}}
bool b3() { return (vi >> b.u) < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool b4() { return b.n < vu; } // rel-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool b5() { return b.uc + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
bool b6() { return b.us < vu; }
bool e1() { return vi == vu; } // eq-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool e2() { return vu != vl; } // eq-warning {{comparison of integers of different signs}} // std-warning {{comparison of integers of different signs}}
bool e3() { return vuc + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
bool e4() { return vi == (vu & 0xff); } // eq-warning {{comparison of integers of different signs}}

bool s1() { return vi < 3u; } // std-warning {{comparison of integers of different signs}}
bool s2() { return 5 < vu; }
bool s3() { return vi < size(); } // std-warning {{comparison of integers of different signs}}
bool s4() { return vl == vull; } // std-warning {{comparison of integers of different signs}}
bool s5() { return (int)vu < vu; } // std-warning {{comparison of integers of different signs}}
bool s6() { return int(size()) == vu; } // std-warning {{comparison of integers of different signs}}
bool s7() { return (int)vs8 < vu; } // std-warning {{comparison of integers of different signs}}
bool s8() { return vuc < vu; }
bool s9() { return b.u + 1 < vu; }
bool s10() { return (int)vu < (int)vuc; }
