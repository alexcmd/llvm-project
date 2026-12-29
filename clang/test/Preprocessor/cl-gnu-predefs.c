// CL-DX-GNU-PREDEFS, CL-PREDEF-SET: cl defines none of the GNU-style macros
// below. In cl mode (clang identity hidden) clang-cl has none of them either;
// those the resource headers read are visible in these headers only.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP -- %s | FileCheck --check-prefix=CL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP /clang:-fms-clang-identity -- %s | FileCheck --check-prefix=ID %s

#ifdef __amd64
amd64_defined
#endif
#ifdef __SSE__
sse_defined
#endif
#ifdef __SIZEOF_INT__
sizeof_int_defined
#endif
#ifdef __INT_FAST8_TYPE__
int_fast8_defined
#endif
#ifdef __PIC__
pic_defined
#endif
#ifdef __USER_LABEL_PREFIX__
user_label_prefix_defined
#endif
#ifdef __SIZEOF_INT128__
sizeof_int128_defined
#endif
#ifdef __FLT16_MANT_DIG__
flt16_mant_dig_defined
#endif
// CL-NOT: _defined
// CL: hidden: x86_64 __x86_64__ sse2 __SSE2__ size_type __SIZE_TYPE__ flt_mant __FLT_MANT_DIG__
// ID: amd64_defined
// ID: sse_defined
// ID: sizeof_int_defined
// ID: int_fast8_defined
// ID: pic_defined
// ID: user_label_prefix_defined
// ID: sizeof_int128_defined
// ID: flt16_mant_dig_defined
// ID: hidden: x86_64 1 sse2 1 size_type long long unsigned int flt_mant 24
hidden: x86_64 __x86_64__ sse2 __SSE2__ size_type __SIZE_TYPE__ flt_mant __FLT_MANT_DIG__
