// CL-IDENTITY(MM-PREFETCH-HINT): with _MSC_VER, the _mm_prefetch builtin
// takes cl's hint encoding (the values <winnt.h> defines): 0 NTA, 1 T0, 2 T1,
// 3 T2, 4 PREFETCHW, 6/7 PREFETCHIT1/PREFETCHIT0 (x64, code address only),
// any other constant NTA; _m_prefetch/_m_prefetchw are PREFETCH/PREFETCHW
// whatever the target features. Without _MSC_VER nothing changes.

// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - -DWINNT_ONLY %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - -DXMM_FIRST %s | FileCheck %s --check-prefixes=MS,MS64
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm -o - %s | FileCheck %s --check-prefixes=MS,MS32
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -S -O2 -o - %s | FileCheck %s --check-prefix=ASM
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -emit-llvm -o - -DGNU %s | FileCheck %s --check-prefix=GNU
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -fsyntax-only -verify=sema -DSEMA_ERRORS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -I %S/../../Headers/Inputs/ms-sdk-hints -emit-llvm-only -verify=cg -DCG_ERRORS %s

#if defined(GNU)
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
  _mm_prefetch(p, h); // sema-error {{argument to '_mm_prefetch' must be a constant integer}}
}
#elif defined(CG_ERRORS)
extern char data[];
void code(void);
void cg(const char *p) {
  _mm_prefetch(data, 7); // cg-error {{_mm_prefetch hint 7 requires a code address}}
  _mm_prefetch((const char *)code + 16, 6); // cg-error {{_mm_prefetch hint 6 requires a code address}}
  _mm_prefetch(p, 7); // cg-error {{_mm_prefetch hint 7 requires a code address}}
}
#else

// MS-LABEL: define {{.*}}void @hint_t0(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
// ASM-LABEL: hint_t0:
// ASM: prefetcht0 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t0(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
void hint_t0(const char *p) { _mm_prefetch(p, _MM_HINT_T0); }

// MS-LABEL: define {{.*}}void @hint_t1(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 2, i32 1)
// ASM-LABEL: hint_t1:
// ASM: prefetcht1 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t1(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 2, i32 1)
void hint_t1(const char *p) { _mm_prefetch(p, _MM_HINT_T1); }

// MS-LABEL: define {{.*}}void @hint_t2(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
// ASM-LABEL: hint_t2:
// ASM: prefetcht2 (%rcx)
// GNU-LABEL: define {{.*}}void @hint_t2(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
void hint_t2(const char *p) { _mm_prefetch(p, _MM_HINT_T2); }

// MS-LABEL: define {{.*}}void @hint_nta(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
// ASM-LABEL: hint_nta:
// ASM: prefetchnta (%rcx)
// GNU-LABEL: define {{.*}}void @hint_nta(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
void hint_nta(const char *p) { _mm_prefetch(p, _MM_HINT_NTA); }

#ifndef GNU
// MS-LABEL: define {{.*}}void @hint_4(
// MS: call void asm sideeffect "prefetchw $0", "*m"(ptr elementtype(i8) %{{.*}})
// ASM-LABEL: hint_4:
// ASM: prefetchw (%rcx)
void hint_4(const char *p) { _mm_prefetch(p, 4); }

// MS-LABEL: define {{.*}}void @hint_5(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 0, i32 1)
void hint_5(const char *p) { _mm_prefetch(p, 5); }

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
// MS64: call void asm sideeffect "prefetchit1 $0", "*m"(ptr elementtype(i8) @code)
// MS64: call void asm sideeffect "prefetchit0 $0", "*m"(ptr elementtype(i8) @code)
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
// MS: call void asm sideeffect "prefetch $0", "*m"(ptr elementtype(i8) %{{.*}})
// ASM-LABEL: m_prefetch:
// ASM: prefetch (%rcx)
// GNU-LABEL: define {{.*}}void @m_prefetch(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
void m_prefetch(void *p) { _m_prefetch(p); }

// MS-LABEL: define {{.*}}void @m_prefetchw(
// MS: call void asm sideeffect "prefetchw $0", "*m"(ptr elementtype(i8) %{{.*}})
// ASM-LABEL: m_prefetchw:
// ASM: prefetchw (%rcx)
// GNU-LABEL: define {{.*}}void @m_prefetchw(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 1, i32 3, i32 1)
void m_prefetchw(void *p) { _m_prefetchw(p); }

#endif
