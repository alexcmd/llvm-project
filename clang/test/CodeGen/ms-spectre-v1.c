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
int arr2[100];
int gsum;
struct T { unsigned i; int v[10]; };

// The classic bounds check: an LFENCE starts the then branch.
// CHECK-LABEL: define dso_local {{.*}}@f01(
// CHECK: br i1
// CHECK: call void {{@llvm.x86.sse2.lfence\(\)|asm sideeffect "lfence"}}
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
// CHECK-NEXT: call void {{@llvm.x86.sse2.lfence\(\)|asm sideeffect "lfence"}}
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
// OPT-NEXT: call void {{@llvm.x86.sse2.lfence\(\)|asm sideeffect "lfence"}}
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

// What the loaded value does decides (cl 14.51): returned, passed or kept
// in a local that is returned: an LFENCE; stored to memory or dropped: none;
// used in another address (also of a store): an LFENCE.
// CHECK-LABEL: define dso_local {{.*}}@M1(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int M1(unsigned x) { int s = 0; if (x < 100) s += arr[x]; return s; }
// CHECK-LABEL: define dso_local {{.*}}@M2(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int M2(unsigned x) { if (x < 100) gsum += arr[x]; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@N4(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int N4(unsigned x) { if (x < 100) gsum = arr[arr2[x]]; return 0; }
// CHECK-LABEL: define dso_local {{.*}}@P9(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int P9(unsigned x) { if (x < 100) arr2[arr[x] & 7] = 1; return 0; }
// A local copy kept in a local, a value only compared: none.
// CHECK-LABEL: define dso_local {{.*}}@P7(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int P7(unsigned x) { int s = 0; if (x < 100) s = x; return s; }
// CHECK-LABEL: define dso_local {{.*}}@P1(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int P1(unsigned x) { if (x < 100) { if (arr[x]) sink(0); } return 0; }
// A returned comparison: /Od branches on it, optimized code returns it.
// CHECK-LABEL: define dso_local {{.*}}@P3(
// OPT: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int P3(unsigned x) { if (x < 100) return arr[x] == 3; return 0; }

// /Od: a for or while condition guards the body; inside a loop an outer or
// inner if guard only counts calls.
// CHECK-LABEL: define dso_local {{.*}}@f25(
// OD: lfence
// OD-NOT: lfence
// OPT-NOT: lfence
// CHECK: {{^}}}
int f25(int *p, int n, int key) { for (int i = 0; i < n; ++i) if (p[i] == key) return i; return -1; }
// CHECK-LABEL: define dso_local {{.*}}@M14(
// OD: for.body:
// OD-NEXT: call void {{@llvm.x86.sse2.lfence\(\)|asm sideeffect "lfence"}}
// OD-NOT: lfence
// OPT-NOT: lfence
// CHECK: {{^}}}
int M14(int n) { for (int i = 0; i < n; ++i) sink(i); return 0; }
// CHECK-LABEL: define dso_local {{.*}}@L7(
// CHECK-NOT: lfence
// CHECK: {{^}}}
int L7(int *p, int n, int key) { int s = 0; for (int i = 0; i < n; ++i) if (p[i] == key) s += arr[i]; return s; }
// CHECK-LABEL: define dso_local {{.*}}@L16(
// OD: lfence
// OD-NOT: lfence
// OPT-NOT: lfence
// CHECK: {{^}}}
int L16(unsigned *idx, int n) { int s = 0; for (int i = 0; i < n; ++i) if (idx[i] == 3) s += arr[idx[i]]; return s; }
// CHECK-LABEL: define dso_local {{.*}}@n10(
// OD: lfence
// OD-NOT: lfence
// OPT-NOT: lfence
// CHECK: {{^}}}
int n10(unsigned x) { for (; x < 1000; x += 7) { if (x < 100) sink(arr[x]); } return 0; }
// CHECK-LABEL: define dso_local {{.*}}@M3(
// CHECK: lfence
// CHECK-NOT: lfence
// CHECK: {{^}}}
int M3(unsigned x) { for (unsigned j = 0; j < 10; ++j) { if (x < 100) sink(x); } return 0; }
// CHECK-LABEL: define dso_local {{.*}}@M4(
// OPT: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int M4(unsigned x) { for (unsigned j = 0; j < 10; ++j) { if (x < 100) return x; } return 0; }

// Optimized: a bool set from a comparison guards.
// CHECK-LABEL: define dso_local {{.*}}@k16(
// OPT: lfence
// OPT-NOT: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int k16(unsigned x) { _Bool b = x < 100; if (b) return arr[x]; return 0; }
// Optimized x64: the variable of the switch is known in its case.
// CHECK-LABEL: define dso_local {{.*}}@n14(
// X64OPT-NOT: lfence
// X86OPT: lfence
// OD: lfence
// CHECK: {{^}}}
int n14(unsigned x) { switch (x) { case 1: if (x < 100) return arr[x]; } return 0; }
// Optimized: both sides need one: one LFENCE before the if.
// CHECK-LABEL: define dso_local {{.*}}@k01(
// OPT: call void {{@llvm.x86.sse2.lfence\(\)|asm sideeffect "lfence"}}
// OPT-NOT: lfence
// OPT: br i1
// OPT-NOT: lfence
// OD: br i1
// OD: lfence
// OD: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int k01(unsigned x) { if (x < 100) return arr[x]; else return arr2[x & 63]; }
// Optimized x64: both sides read the same array: none (cl selects the index).
// CHECK-LABEL: define dso_local {{.*}}@k21(
// X64OPT-NOT: lfence
// X86OPT: lfence
// X86OPT-NOT: lfence
// OD: lfence
// OD-NOT: lfence
// CHECK: {{^}}}
int k21(unsigned x) { if (x < 100) return arr[x]; else return arr[0]; }

// __declspec(spectre(nomitigation)).
// CHECK-LABEL: define dso_local {{.*}}@f26(
// CHECK-NOT: lfence
// CHECK: {{^}}}
__declspec(spectre(nomitigation)) int f26(unsigned x) { if (x < 100) return arr[x]; return 0; }
