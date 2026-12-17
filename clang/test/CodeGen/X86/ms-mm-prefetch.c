// CL-IDENTITY(MM-PREFETCH-HINT): with _MSC_VER, the _mm_prefetch builtin
// takes cl's hint encoding (the values <winnt.h> defines): 0 NTA, 1 T0, 2 T1,
// 3 T2, 4 PREFETCHW, 6/7 PREFETCHIT1/PREFETCHIT0 (x64, address of a function
// that is not dllimport), any other constant NTA with cl's C4556 outside
// 0..7 (x64) / 0..4 (x86); a floating constant is truncated. _m_prefetch/
// _m_prefetchw are PREFETCH/PREFETCHW, and without SSE the PREFETCHNTA/T0/T1/
// T2 hints are asm too, whatever the target features. The asm only reads *p.
// Other targets keep the GNU encoding, also with a user-defined _MSC_VER.

// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - -DWINNT_ONLY %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - -DXMM_FIRST %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -target-cpu pentium4 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - %s | FileCheck %s --check-prefixes=MS,MS32
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -S -O2 -o - %s | FileCheck %s --check-prefix=ASM
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -emit-llvm -o - -DGNU %s | FileCheck %s --check-prefix=GNU
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -fsyntax-only -verify=sema -DSEMA_ERRORS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-codegen-only -verify=cg -DCG_ERRORS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -fsyntax-only -verify=range,range64 -DRANGE %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -fsyntax-only -verify=range,range32 -DRANGE %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -target-feature -sse -target-feature -sse2 -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - -DWINNT_ONLY %s | FileCheck %s --check-prefix=NOSSE
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -emit-llvm -o - -D_MSC_VER=1944 -DUSER_MSC_VER -DGNU %s | FileCheck %s --check-prefix=GNU
// RUN: %clang_cc1 -triple x86_64-w64-windows-gnu -ffreestanding -emit-llvm -o - -D_MSC_VER=1944 -DUSER_MSC_VER -DGNU %s | FileCheck %s --check-prefix=GNU

#if defined(USER_MSC_VER)
#include <xmmintrin.h>
void _mm_prefetch(char const *, int);
void _m_prefetch(void *);
void _m_prefetchw(volatile const void *);
#elif defined(GNU)
#include <x86intrin.h>
#elif defined(WINNT_ONLY)
#include <winnt.h>
void _m_prefetch(void *);
void _m_prefetchw(volatile const void *);
#elif defined(XMM_FIRST)
#include <intrin.h>
#include <winnt.h>
#else
#include <winnt.h>
#include <intrin.h>
#endif

#if defined(SEMA_ERRORS)
void sema(const char *p, int h) {
  const int c = 1;
  const double d = 1.0;
  _mm_prefetch(p, h); // sema-error {{argument to '_mm_prefetch' must be a constant integer}}
  _mm_prefetch(p, c); // sema-error {{argument to '_mm_prefetch' must be a constant integer}}
  _mm_prefetch(p, d); // sema-error {{argument to '_mm_prefetch' must be a constant integer}}
}
#elif defined(CG_ERRORS)
extern char data[];
void code(void);
__declspec(dllimport) void imported(void);
void cg(const char *p) {
  _mm_prefetch(data, 7); // cg-error {{Code address required}}
  _mm_prefetch((const char *)code + 16, 6); // cg-error {{Code address required}}
  _mm_prefetch(p, 7); // cg-error {{Code address required}}
  _mm_prefetch((const char *)imported, 7); // cg-error {{Code address required}}
}
// cl 19.44 reports C7035 in every function, also in a deferred (static
// inline) one: the error does not stop CodeGen.
void cg2(const char *p) {
  _mm_prefetch(p, 6); // cg-error {{Code address required}}
}
static __inline void cg3(const char *p) { _mm_prefetch(p, 7); } // cg-error {{Code address required}}
void cg4(const char *p) { cg3(p); }
#elif defined(RANGE)
void range(const char *p) {
  _mm_prefetch(p, -1); // range64-warning {{value of intrinsic immediate argument '-1' is out of range '0 - 7'}} range32-warning {{value of intrinsic immediate argument '-1' is out of range '0 - 4'}}
  _mm_prefetch(p, 0);
  _mm_prefetch(p, 4);
  _mm_prefetch(p, 5); // range32-warning {{value of intrinsic immediate argument '5' is out of range '0 - 4'}}
  _mm_prefetch(p, 8); // range64-warning {{value of intrinsic immediate argument '8' is out of range '0 - 7'}} range32-warning {{value of intrinsic immediate argument '8' is out of range '0 - 4'}}
  _mm_prefetch(p, 255); // range64-warning {{'255' is out of range '0 - 7'}} range32-warning {{'255' is out of range '0 - 4'}}
  // A floating hint also gives the conversion warning: cl's C4244 (level 2,
  // like -Wliteral-conversion in clang-cl). cl 19.44 in C also warns C4556
  // for an in-range floating hint, printing an address as the value, and
  // crashes (C1001) on x86 for one outside 0..4: not reproduced.
  _mm_prefetch(p, 7.5); // range-warning {{changes value from 7.5 to 7}} range32-warning {{'7' is out of range '0 - 4'}}
  _mm_prefetch(p, 1e10); // range-warning {{implicit conversion of out of range value from 'double' to 'int' is undefined}} range64-warning {{'10000000000' is out of range '0 - 7'}} range32-warning {{'10000000000' is out of range '0 - 4'}}
}
#else

// MS-LABEL: define {{.*}}void @hint_t0(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
// ASM-LABEL: hint_t0:
// ASM: prefetcht0 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t0(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
// NOSSE-LABEL: define {{.*}}void @hint_t0(
// NOSSE: call void asm sideeffect "prefetcht0 $0", "*m"(ptr readonly elementtype(i8) captures(none) %{{.*}}) #[[PFATTR:[0-9]+]]
void hint_t0(const char *p) { _mm_prefetch(p, _MM_HINT_T0); }

// MS-LABEL: define {{.*}}void @hint_t1(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 2, i32 1)
// ASM-LABEL: hint_t1:
// ASM: prefetcht1 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t1(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 2, i32 1)
// NOSSE-LABEL: define {{.*}}void @hint_t1(
// NOSSE: call void asm sideeffect "prefetcht1 $0"
void hint_t1(const char *p) { _mm_prefetch(p, _MM_HINT_T1); }

// MS-LABEL: define {{.*}}void @hint_t2(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
// ASM-LABEL: hint_t2:
// ASM: prefetcht2 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t2(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
// NOSSE-LABEL: define {{.*}}void @hint_t2(
// NOSSE: call void asm sideeffect "prefetcht2 $0"
void hint_t2(const char *p) { _mm_prefetch(p, _MM_HINT_T2); }

// MS-LABEL: define {{.*}}void @hint_nta(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// ASM-LABEL: hint_nta:
// ASM: prefetchnta (%rcx)
// GNU-LABEL: define {{.*}}void @hint_nta(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// NOSSE-LABEL: define {{.*}}void @hint_nta(
// NOSSE: call void asm sideeffect "prefetchnta $0"
void hint_nta(const char *p) { _mm_prefetch(p, _MM_HINT_NTA); }

#ifndef GNU
// MS-LABEL: define {{.*}}void @hint_4(
// MS: call void asm sideeffect "prefetchw $0", "*m"(ptr readonly elementtype(i8) captures(none) %{{.*}}) #[[PFATTR:[0-9]+]]
// NOSSE-LABEL: define {{.*}}void @hint_4(
// NOSSE: call void asm sideeffect "prefetchw $0"
// ASM-LABEL: hint_4:
// ASM: prefetchw (%rcx)
void hint_4(const char *p) { _mm_prefetch(p, 4); }

// MS-LABEL: define {{.*}}void @hint_5(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// NOSSE-LABEL: define {{.*}}void @hint_5(
// NOSSE: call void asm sideeffect "prefetchnta $0"
void hint_5(const char *p) { _mm_prefetch(p, 5); }

// A floating constant hint is truncated toward zero (cl).
// MS-LABEL: define {{.*}}void @hint_float(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 2, i32 1)
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// ASM-LABEL: hint_float:
// ASM: prefetcht0 (%rcx)
// ASM: prefetcht1 (%rcx)
// ASM: prefetchnta (%rcx)
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
void hint_float(const char *p) {
  _mm_prefetch(p, 1.9);
  _mm_prefetch(p, 2.5f);
  _mm_prefetch(p, -0.5);
  _mm_prefetch(p, 1e10);
}

// A label address goes through a register (an "*m" operand asserts).
// MS-LABEL: define {{.*}}void @label_addr(
// MS: call void asm sideeffect "prefetchw ($0)", "r"(ptr readonly captures(none) blockaddress(@label_addr, %{{.*}}))
// NOSSE-LABEL: define {{.*}}void @label_addr(
// NOSSE: call void asm sideeffect "prefetcht0 ($0)", "r"(ptr readonly captures(none) blockaddress(@label_addr, %{{.*}}))
void label_addr(void) {
l:
  _mm_prefetch((const char *)&&l, 4);
  _mm_prefetch((const char *)&&l, 1);
}

// The asm only reads *p: the load of *p is not repeated after it (as with
// cl and with llvm.prefetch).
// ASM-LABEL: no_reload:
// ASM: movl (%rcx), %eax
// ASM: prefetchw (%rcx)
// ASM: prefetch (%rcx)
// ASM-NOT: (%rcx)
// ASM: addl %eax, %eax
int no_reload(int *p) {
  int a = *p;
  _mm_prefetch((const char *)p, 4);
  _m_prefetch(p);
  return a + *p;
}

// MS-LABEL: define {{.*}}void @hint_other(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
void hint_other(const char *p) {
  _mm_prefetch(p, 8);
  _mm_prefetch(p, -1);
  _mm_prefetch(p, 1000000);
}

void code(void);
// MS-LABEL: define {{.*}}void @hint_6_7(
// MS64: call void asm sideeffect "prefetchit1 $0", "*m"(ptr readonly elementtype(i8) captures(none) @code)
// MS64: call void asm sideeffect "prefetchit0 $0", "*m"(ptr readonly elementtype(i8) captures(none) @code)
// MS32: call void @llvm.prefetch.p0(ptr @code, i32 0, i32 0, i32 1)
// MS32: call void @llvm.prefetch.p0(ptr @code, i32 0, i32 0, i32 1)
// ASM-LABEL: hint_6_7:
// ASM: prefetchit1 code(%rip)
// ASM: prefetchit0 code(%rip)
void hint_6_7(void) {
  _mm_prefetch((const char *)code, 6);
  _mm_prefetch((const char *)&code, 7);
}
#endif

// MS-LABEL: define {{.*}}void @m_prefetch(
// MS: call void asm sideeffect "prefetch $0", "*m"(ptr readonly elementtype(i8) captures(none) %{{.*}})
// ASM-LABEL: m_prefetch:
// ASM: prefetch (%rcx)
// GNU-LABEL: define {{.*}}void @m_prefetch(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
void m_prefetch(void *p) { _m_prefetch(p); }

// MS-LABEL: define {{.*}}void @m_prefetchw(
// MS: call void asm sideeffect "prefetchw $0", "*m"(ptr readonly elementtype(i8) captures(none) %{{.*}})
// ASM-LABEL: m_prefetchw:
// ASM: prefetchw (%rcx)
// GNU-LABEL: define {{.*}}void @m_prefetchw(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 1, i32 3, i32 1)
void m_prefetchw(void *p) { _m_prefetchw(p); }

// MS: attributes #[[PFATTR]] = { nounwind memory(argmem: read, inaccessiblemem: readwrite) }

#endif
