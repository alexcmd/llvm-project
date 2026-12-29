// REQUIRES: x86-registered-target
// CL-PREDEF-SET: a string literal next to __FUNCTION__ or __FUNCSIG__ gets the
// text the name has alone: with the class, and cl's spelling of the signature
// (cl 14.51).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /clang:-S /clang:-emit-llvm /clang:-o- -- %s | FileCheck %s

extern "C" int puts(const char *);
extern "C" int _putws(const wchar_t *);
#define WIDEN2(x) L##x
#define WIDEN(x) WIDEN2(x)
struct S {
  S() { puts("c " __FUNCTION__); }
  void in(S *) const {
    puts("x " __FUNCTION__ " z");
    puts("s " __FUNCSIG__);
    puts("d " __FUNCDNAME__);
    _putws(L"w " __FUNCTION__);
  }
};
namespace N {
void nf() { puts("n " __FUNCTION__); }
}
int main() {
  S().in(nullptr);
  N::nf();
}

// CHECK-DAG: c"c S::S\00"
// CHECK-DAG: c"x S::in z\00"
// CHECK-DAG: c"s void __cdecl S::in(struct S *) const\00"
// CHECK-DAG: c"d ?in@S@@QEBAXPEAU1@@Z\00"
// CHECK-DAG: [9 x i16] [i16 119, i16 32, i16 83, i16 58, i16 58, i16 105, i16 110, i16 0
// CHECK-DAG: c"n N::nf\00"
