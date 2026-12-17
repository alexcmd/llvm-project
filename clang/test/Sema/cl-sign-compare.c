// CL-SIGN-COMPARE in C: cl 19.51 (observed) goes by the types as in C++; the
// result of a comparison, && and || is an int like any other, only !x is silent,
// also when cast.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 -Xclang -verify=rel -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W4 -Xclang -verify=rel,eq -- %s

// none-no-diagnostics

extern int vi, vj; extern unsigned vu; extern unsigned char vuc; extern unsigned short vus; extern char vc; extern short vs; extern long vl; extern unsigned long vul; extern long long vll; extern unsigned long long vull; extern _Bool vb; enum E { E0 }; extern enum E ve; extern double vd; extern int *vp;
int size(void); unsigned long long usz(void);
int c1(void) { return (vi & 3) == vu; } // eq-warning {{comparison of integers of different signs}}
int c2(void) { return (vi & 3) < vu; } // rel-warning {{comparison of integers of different signs}}
int c3(void) { return vuc + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
int c4(void) { return vus + 1 < vu; } // rel-warning {{comparison of integers of different signs}}
int c5(void) { return (vb ? 1 : 2) < vu; } // rel-warning {{comparison of integers of different signs}}
int c8(void) { return (vi < 3) == vu; } // eq-warning {{comparison of integers of different signs}}
int c9(void) { return (vi < 3) < vu; } // rel-warning {{comparison of integers of different signs}}
int c10(void) { return !vi == vu; }
int c11(void) { return (vi && vj) == vu; } // eq-warning {{comparison of integers of different signs}}
int c12(void) { return (vi == vj) == (vu != 0); }
int c13(void) { return (vu > 3) == vu; } // eq-warning {{comparison of integers of different signs}}
int c14(void) { return vb == vu; }
int c15(void) { return vb + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
int c16(void) { return vuc == vu; }
int c17(void) { return vc == vu; } // eq-warning {{comparison of integers of different signs}}
int c18(void) { return 'a' == vu; }
int c19(void) { return 'a' + vuc == vu; } // eq-warning {{comparison of integers of different signs}}
int c20(void) { return vi == (vu & 0xff); } // eq-warning {{comparison of integers of different signs}}
int c21(void) { return vi == vuc; }
int c22(void) { return vi == vuc + 1u; } // eq-warning {{comparison of integers of different signs}}
int c23(void) { return vi < (vu >> 8); } // rel-warning {{comparison of integers of different signs}}
int c24(void) { return (vu & 1) == vi; } // eq-warning {{comparison of integers of different signs}}
int c25(void) { return (int)vu < vu; }
int c26(void) { return (int)vu == vu; }
int c27(void) { return vi < vull; }
int c28(void) { return (vi & 3) < vull; }
int c29(void) { return (vll & 3) == vull; } // eq-warning {{comparison of integers of different signs}}
int c30(void) { return (long)vu < vu; } // rel-warning {{comparison of integers of different signs}}
int c33(void) { return vi++ < vu; } // rel-warning {{comparison of integers of different signs}}
int c34(void) { return E0 == vu; }
int c35(void) { return sizeof(vi) == vi; }
int c36(void) { return vi == sizeof(vi); }
int c37(void) { return (vi < 3 ? 1 : 0) == vu; } // eq-warning {{comparison of integers of different signs}}
int c38(void) { return (vi < 3) + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
int c39(void) { return (vi < vj) != (vu & 1); } // eq-warning {{comparison of integers of different signs}}
int c40(void) { return (vi >> 1) == vu; } // eq-warning {{comparison of integers of different signs}}
int c41(void) { return (vuc << 2) == vu; } // eq-warning {{comparison of integers of different signs}}
int c42(void) { return (vuc >> 2) < vu; } // rel-warning {{comparison of integers of different signs}}
int c43(void) { return vuc * vuc < vu; } // rel-warning {{comparison of integers of different signs}}
int c44(void) { return ~vuc == vu; } // eq-warning {{comparison of integers of different signs}}
int c45(void) { return -vuc == vu; } // eq-warning {{comparison of integers of different signs}}
int c46(void) { return (int)vuc < vu; }
int c47(void) { return (int)vuc == vu; }
int c48(void) { return (int)vb == vu; }
int c49(void) { return (vd < 1.0) == vu; } // eq-warning {{comparison of integers of different signs}}
int c50(void) { return (vp == 0) == vu; } // eq-warning {{comparison of integers of different signs}}
int c51(void) { return (vi & 3) >= vul; } // rel-warning {{comparison of integers of different signs}}
int c52(void) { return vl == vul; } // eq-warning {{comparison of integers of different signs}}
int c53(void) { return (vu ? vi < 3 : 0) == vu; } // eq-warning {{comparison of integers of different signs}}
int c54(void) { return (!!vi) < vu; }
int c55(void) { return (vi | (vi < 3)) == vu; } // eq-warning {{comparison of integers of different signs}}
int c56(void) { return (vi, vi < 3) == vu; } // eq-warning {{comparison of integers of different signs}}
int c57(void) { return (int)(vi < 3) == vu; } // eq-warning {{comparison of integers of different signs}}
int c58(void) { return vc + 1 < vu; } // rel-warning {{comparison of integers of different signs}}
int c59(void) { return (ve & 1) == vu; } // eq-warning {{comparison of integers of different signs}}
int c60(void) { return size() < vu; } // rel-warning {{comparison of integers of different signs}}
int c61(void) { return (int)usz() < vu; }
int c62(void) { return (char)vi < vu; } // rel-warning {{comparison of integers of different signs}}
int c63(void) { return (short)vu == vu; } // eq-warning {{comparison of integers of different signs}}
int c64(void) { return 5 - vuc < vu; } // rel-warning {{comparison of integers of different signs}}
int c65(void) { return vu == (vi & 0xff); } // eq-warning {{comparison of integers of different signs}}
int n1(void) { return (vi, !vi) == vu; }
int n2(void) { return (vb ? !vi : 0) == vu; } // eq-warning {{comparison of integers of different signs}}
int n3(void) { return (int)!vi == vu; }
int n4(void) { return !vi + 1 == vu; } // eq-warning {{comparison of integers of different signs}}
int n5(void) { return ((!vi)) == vu; }
int n6(void) { return !vp < vu; }
int n7(void) { return !(vi < 3) == vu; }
int n8(void) { return vu == !vi; }
int n9(void) { return (long)!vi < vu; }
int n10(void) { return (!vi & 1) == vu; } // eq-warning {{comparison of integers of different signs}}
int n11(void) { return (vi == 1 ? 3 : 4) == vu; } // eq-warning {{comparison of integers of different signs}}
int n12(void) { return -(vi < 1) == vu; } // eq-warning {{comparison of integers of different signs}}
