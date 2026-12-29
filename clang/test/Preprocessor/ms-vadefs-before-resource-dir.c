// MS-VA-WRAPPER: a Microsoft-shaped vadefs.h in a directory that is searched before the resource directory (clang-cl /I) must not keep clang's own vadefs.h out of the include chain.
// That copy is what turns __crt_va_start into __builtin_va_start; with the Microsoft macro an x86 variadic wrapper (the shape of the UCRT's inline fprintf) is inlined with a va_list that is not the argument list.
// The stand-in below is written here and holds no Microsoft text.
// RUN: rm -rf %t && split-file %s %t

// RUN: %clang_cl --target=i686-pc-windows-msvc /nologo /X /I %t/ms /clang:-E /clang:-dM -- %t/va.c | FileCheck --check-prefix=MACRO %s
// RUN: %clang_cl --target=i686-pc-windows-msvc /nologo /X /imsvc %t/ms /clang:-E /clang:-dM -- %t/va.c | FileCheck --check-prefix=MACRO %s

// RUN: %clang_cl --target=i686-pc-windows-msvc /nologo /X /I %t/ms /O2 /clang:-S /clang:-emit-llvm /clang:-o- -- %t/va.c | FileCheck --check-prefix=VA %s
// RUN: %clang_cl --target=i686-pc-windows-msvc /nologo /X /imsvc %t/ms /O2 /clang:-S /clang:-emit-llvm /clang:-o- -- %t/va.c | FileCheck --check-prefix=VA %s

// With the Microsoft macro the wrapper is inlined and its va_list is `getelementptr` of a copy of the format argument; the fix keeps clang's wrapper: the call stays and the callee holds llvm.va_start.
// VA-LABEL: define dso_local i32 @main(
// VA-NOT: getelementptr{{.*}}, i32 4
// VA: call i32 (ptr, ...) @myprintf(ptr {{.*}}@"??_C@_{{[0-9A-Z]+}}@{{.*}}", i32 {{.*}}7, double {{.*}}2.000000e+00, ptr {{.*}}%{{[0-9]+}}, i64 {{.*}}1, i64 {{.*}}2)
// VA-LABEL: define {{.*}} i32 @myprintf(ptr noundef %{{[0-9]+}}, ...)
// VA: call void @llvm.va_start.p0(
// VA: call i32 @consume(i32 noundef 4, ptr noundef %{{[0-9]+}}, ptr noundef %{{[0-9]+}})
// VA-NOT: getelementptr{{.*}}, i32 4

// MACRO-DAG: {{^}}#define _INTSIZEOF(n) {{.*}}
// MACRO-DAG: {{^}}#define __crt_va_start{{.*}}__builtin_va_start(ap, param)
// MACRO-NOT: {{^}}#define __crt_va_start{{.*}}__crt_va_start_a

//--- va.c
#include <vadefs.h>

struct S16 {
  long long a, b;
};

extern int consume(int n, const char* fmt, va_list ap);

// The shape of the UCRT's inline stdio wrappers: __crt_va_start on the wrapper's own last named parameter.
__inline int myprintf(const char* fmt, ...) {
  va_list ap;
  __crt_va_start(ap, fmt);
  int r = consume(4, fmt, ap);
  __crt_va_end(ap);
  return r;
}

int main(void) {
  struct S16 s = {1, 2};
  return myprintf("%d %.1f %p %lld %lld", 7, 2.0, &s, s.a, s.b);
}

//--- ms/vadefs.h
#ifndef _VA_LIST_DEFINED
#define _VA_LIST_DEFINED
typedef char* va_list;
#endif
#define _ADDRESSOF(v) (&(v))
#define _INTSIZEOF(n) ((sizeof(n) + sizeof(int) - 1) & ~(sizeof(int) - 1))
#define __crt_va_start_a(ap, v) ((void)(ap = (va_list)_ADDRESSOF(v) + _INTSIZEOF(v)))
#define __crt_va_start(ap, v) __crt_va_start_a(ap, v)
#define __crt_va_arg(ap, t) (*(t*)((ap += _INTSIZEOF(t)) - _INTSIZEOF(t)))
#define __crt_va_end(ap) ((void)(ap = (va_list)0))
