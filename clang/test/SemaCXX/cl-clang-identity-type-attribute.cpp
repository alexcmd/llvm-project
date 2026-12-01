// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -verify=identity -fsyntax-only %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -fno-ms-clang-identity -std=c++17 -verify=cl -fsyntax-only %s

// identity-no-diagnostics
#ifdef __clang__
template <class T> struct VectorSize;
template <class T, unsigned N>
struct VectorSize<T [[clang::ext_vector_type(N)]]> {
  static constexpr unsigned value = N;
};
using Float4 = float __attribute__((ext_vector_type(4)));
static_assert(VectorSize<Float4>::value == 4);
#else
using Scalar = float [[clang::ext_vector_type(4)]]; // cl-warning {{unknown attribute 'clang::ext_vector_type' ignored}}
static_assert(sizeof(Scalar) == sizeof(float));
#endif
