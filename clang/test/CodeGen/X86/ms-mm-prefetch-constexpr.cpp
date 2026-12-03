// CL-IDENTITY(MM-PREFETCH-HINT): a hint that is a constant expression but no
// literal (a constexpr call, a template argument) is evaluated, not taken
// from the emitted IR value (that asserted); cl emits PREFETCHT0 for hint()==1.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=MS
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -ffreestanding -std=c++17 -O2 -S -o - %s | FileCheck %s --check-prefix=ASM
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -ffreestanding -std=c++17 -emit-llvm -o - -DGNU %s | FileCheck %s --check-prefix=GNU

#include <xmmintrin.h>
#ifdef GNU
#undef _mm_prefetch
extern "C" void _mm_prefetch(char const *, int);
#endif

constexpr int hint() { return 1; }
template <int H> void tpl(const char *p) { _mm_prefetch(p, H); }

// MS-LABEL: define {{.*}}@"?ce@@YAXPEBD@Z"(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 3, i32 1)
// ASM-LABEL: "?ce@@YAXPEBD@Z":
// ASM: prefetcht0 (%rcx)
// GNU-LABEL: define {{.*}}@_Z2cePKc(
// GNU: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
void ce(const char *p) { _mm_prefetch(p, hint()); }

// MS-LABEL: define {{.*}}@"??$tpl@$02@@YAXPEBD@Z"(
// MS: call void @llvm.prefetch.p0(ptr %{{.*}}, i32 0, i32 1, i32 1)
template void tpl<3>(const char *);
