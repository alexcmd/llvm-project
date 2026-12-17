// CL-IDENTITY(MM-PREFETCH-HINT): cl 19.51 (observed) decides C7035 in its
// optimizer: once per copy that inlining makes, also for a copy whose argument
// is a function; none in a branch that folds away, and none when the operand
// becomes the address of a function inside the function itself. An unrolled
// loop is one report.

// REQUIRES: x86-registered-target
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Od /Fo%t.obj -Xclang -verify=od -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Ob0 -DOB0 /Fo%t.obj -Xclang -verify=ob0 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Fo%t.obj -Xclang -verify=o2 -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 -DGOOD /FA /Fa%t.asm /Fo%t.obj -Xclang -verify=good -- %s
// RUN: FileCheck %s --input-file=%t.asm

// good-no-diagnostics

extern "C" void _mm_prefetch(char const *, int);
extern "C" void fn();
extern int data;

// CHECK-LABEL: local:
// CHECK: prefetchit0 {{.*}}fn
extern "C" void local() {
  const void *p = (const void *)fn;
  _mm_prefetch((const char *)p, 7); // od-error {{Code address required}}
}

#ifndef GOOD
static inline void h(const void *p) {
  _mm_prefetch((const char *)p, 7); // od-error {{Code address required}} ob0-error {{Code address required}} o2-error 3 {{Code address required}}
}
void a1() { h((const void *)fn); }
void a2() { h(&data); h(&data + 1); }

void e1(const void *p) {
  _mm_prefetch((const char *)p, 6); // od-error {{Code address required}} ob0-error {{Code address required}} o2-error 2 {{Code address required}}
}
void e2(const void *p) { e1(p); }

// The optimizer also sees through zero() without inlining.
#ifndef OB0
static inline int zero() { return 0; }
void dead(const void *p) {
  if (zero())
    _mm_prefetch((const char *)p, 7); // od-error {{Code address required}}
}
#endif

void loop(const char *p) {
  for (int i = 0; i < 4; ++i)
    _mm_prefetch(p + i, 7); // od-error {{Code address required}} ob0-error {{Code address required}} o2-error {{Code address required}}
}
#endif
