// CL-SPECTRE: where /Qspectre (cc1 -fms-spectre=v1) puts its LFENCEs, as cl
// 14.51 does (black-box probes, CGSpectre.cpp).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-spectre=v1 \
// RUN:   -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,OPT,X64OPT %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-spectre=v1 \
// RUN:   -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,OPT,X86OPT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-spectre=v1 \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,OD %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -O2 -disable-llvm-passes -emit-llvm -o - %s | FileCheck --check-prefix=NONE %s
// NONE-NOT: lfence

unsigned char a1[256];
unsigned a1_size = 16;
unsigned char a2[256 * 512];
int arr[100];
int *gp;
unsigned gidx;
void sink(int);
struct T { unsigned i; int v[10]; };

// The classic bounds check: an LFENCE starts the then branch.
// CHECK-LABEL: define dso_local {{.*}}@f01(
// CHECK: br i1
// CHECK: call void @llvm.x86.sse2.lfence()
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f01(unsigned x) { if (x < a1_size) return a2[a1[x] * 512]; return 0; }

// A store only: no LFENCE.
// CHECK-LABEL: define dso_local {{.*}}@f05(
// CHECK-NOT: lfence
// CHECK: {{^}}}
void f05(unsigned x, int v) { if (x < 100) arr[x] = v; }

// Equality and plain truth tests are no guards.
// CHECK-LABEL: define dso_local {{.*}}@f07(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f07(int c, int *p) { if (c) return *p; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@g07(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int g07(unsigned x) { if (x == 5) return arr[x]; return 0; }

// A loop condition is no guard.
// CHECK-LABEL: define dso_local {{.*}}@f08(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f08(int *p, int n) { int s = 0; for (int i = 0; i < n; ++i) s += p[i]; return s; }

// A pointer comparison guards the pointer.
// CHECK-LABEL: define dso_local {{.*}}@f06(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f06(int *p, int *end) { if (p < end) return *p; return 0; }

// Nested checks: one LFENCE, in the inner branch.
// CHECK-LABEL: define dso_local {{.*}}@f12(
// CHECK: br i1
// CHECK: br i1
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f12(unsigned i, unsigned j) { if (i < 10) { if (j < 10) return arr[i * 10 + j]; } return 0; }

// ?: arms.
// CHECK-LABEL: define dso_local {{.*}}@f14(
// CHECK: cond.true:
// CHECK-NEXT: call void @llvm.x86.sse2.lfence()
// CHECK-NOT: lfence
// CHECK: {{^}}}
int f14(unsigned x) { return x < 100 ? arr[x] : 0; }

// A 64-bit index on x86 when optimizing is no guard.
// CHECK-LABEL: define dso_local {{.*}}@f18(
// X64OPT: lfence
// X86OPT-NOT: lfence
// OD: lfence
// CHECK: {{^}}}
int f18(unsigned long long x) { if (x < 256) return a1[x]; return 0; }

// The other branch, also after an if that does not fall through (optimized).
// CHECK-LABEL: define dso_local {{.*}}@g01(
// CHECK: lfence
// CHECK: {{^}}}
int g01(unsigned x) { if (x >= 100) return arr[x & 63]; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@g02(
// OPT: if.end:
// OPT-NEXT: call void @llvm.x86.sse2.lfence()
// OD-NOT: lfence
// CHECK: {{^}}}
int g02(unsigned x) { if (x < 100) return 5; return arr[x & 63]; }

// Unrelated variable: no LFENCE.
// CHECK-LABEL: define dso_local {{.*}}@g26(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int g26(unsigned x, int c) { if (c > 3) return arr[x & 63]; return 0; }

// The value itself: a read from memory at /Od, and of a parameter on x86.
// CHECK-LABEL: define dso_local {{.*}}@g20(
// X64OPT-NOT: lfence
// X86OPT: lfence
// OD: lfence
// CHECK: {{^}}}
int g20(unsigned x) { if (x < 100) return x; return 0; }

// A field, a global: no guard. A local copy of either: a guard.
// CHECK-LABEL: define dso_local {{.*}}@g22(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int g22(struct T *t) { if (t->i < 10) return t->v[t->i]; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@k09(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int k09(void) { if (gidx < 100) return arr[gidx]; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@m03(
// CHECK: lfence
// CHECK: {{^}}}
int m03(void) { unsigned v = gidx; if (v < 100) return arr[v]; return 0; }

// A value computed from the guarded one; a call argument.
// CHECK-LABEL: define dso_local {{.*}}@k07(
// CHECK: lfence
// CHECK: {{^}}}
int k07(unsigned x) { if (x < 99) { unsigned t = x + 1; return arr[t]; } return 0; }
// CHECK-LABEL: define dso_local {{.*}}@k30(
// CHECK: lfence
// CHECK: {{^}}}
int k30(unsigned x) { if (x < 100) sink(x); return 0; }

// || on the true side guards nothing.
// CHECK-LABEL: define dso_local {{.*}}@k19(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int k19(unsigned x, unsigned y) { if (x < 100 || y < 5) return arr[x & 63]; return 0; }

// An induction variable is no guard when optimizing.
// CHECK-LABEL: define dso_local {{.*}}@k20(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int k20(unsigned n, unsigned m) { int s = 0; for (unsigned i = 0; i < n; i++) { if (i < m) s += arr[i & 63]; } return s; }

// An LFENCE at the start of the outer branch covers the inner one.
// CHECK-LABEL: define dso_local {{.*}}@n07(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int n07(unsigned x, unsigned y) { if (x < 100) { if (y < 100) return arr[y]; return arr[x]; } return 0; }

// A loop body inside the branch: counted when optimizing, not at /Od.
// CHECK-LABEL: define dso_local {{.*}}@n03(
// OPT: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int n03(unsigned x, int m) { int s = 0; if (x < 100) { for (int i = 0; i < m; ++i) s += arr[x]; } return s; }

// __declspec(spectre(nomitigation)).
// CHECK-LABEL: define dso_local {{.*}}@f26(
// CHECK-NOT: lfence
// CHECK: {{^}}}
__declspec(spectre(nomitigation)) int f26(unsigned x) { if (x < 100) return arr[x]; return 0; }
