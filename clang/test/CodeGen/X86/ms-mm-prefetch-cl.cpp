// CL-IDENTITY(MM-PREFETCH-HINT): review rev0312g F2-F4 in C++ and through the
// cl driver (cl 19.44 observed, x64 and x86):
// - C4556 is level 1 (/W0 and /wd4556 silence it), also for a hint that is
//   a template argument (cl warns at the instantiation); range 0..7 on x64,
//   0..4 on x86.
// - hint 6/7 on a member of a dllimport class is C7035 like any dllimport.
// - without SSE (x64 -mno-sse, x86 /arch:IA32) the SSE hints are still
//   emitted (PREFETCHT0/NTA).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W1 -Xclang -verify=w1,w64 -- %s
// RUN: %clang_cl --target=i686-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W1 -Xclang -verify=w1,w32 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W0 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.44 /Zs /W4 /wd4556 -Xclang -verify=none -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -emit-llvm-only -verify=cg -DCG_ERRORS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -target-feature -sse -target-feature -sse2 -S -O2 -o - -DNOSSE %s | FileCheck %s --check-prefix=NOSSE64
// RUN: %clang_cl --target=i686-pc-windows-msvc -fms-compatibility-version=19.44 /c /O2 /arch:IA32 /FA /Fa%t.asm /Fo%t.obj -DNOSSE -- %s
// RUN: FileCheck %s --check-prefix=IA32 --input-file=%t.asm

// none-no-diagnostics

extern "C" void _mm_prefetch(char const *, int);

#if defined(CG_ERRORS)
struct __declspec(dllimport) S {
  static void m();
};
void cg() {
  _mm_prefetch((const char *)&S::m, 6); // cg-error {{_mm_prefetch hint 6 requires a code address}}
}
#elif defined(NOSSE)
// NOSSE64-LABEL: "?nosse@@YAXPEBD@Z":
// NOSSE64: prefetcht0 (%rcx)
// NOSSE64: prefetchnta (%rcx)
// NOSSE64: prefetcht2 (%rcx)
// IA32-LABEL: "?nosse@@YAXPBD@Z":
// IA32: prefetcht0 byte ptr [[REG:\[e[a-d]x\]]]
// IA32: prefetchnta byte ptr [[REG]]
// IA32: prefetcht2 byte ptr [[REG]]
void nosse(const char *p) {
  _mm_prefetch(p, 1);
  _mm_prefetch(p, 5);
  _mm_prefetch(p, 3);
}
#else
template <int H> void t(const char *p) {
  _mm_prefetch(p, H); // w64-warning {{value of intrinsic immediate argument '100' is out of range '0 - 7'}} w32-warning {{value of intrinsic immediate argument '100' is out of range '0 - 4'}} w32-warning {{value of intrinsic immediate argument '5' is out of range '0 - 4'}}
}
void f(const char *p) {
  t<100>(p); // w1-note {{in instantiation of function template specialization 't<100>' requested here}}
  t<5>(p); // w32-note {{in instantiation of function template specialization 't<5>' requested here}}
  t<2>(p);
}
#endif
