// CL-DX-NONPOD-VARARG: cl 19.44 passes a class object of non-trivial type
// through '...' as a bitwise copy: the copy constructor is checked but not
// called, the copy is not destroyed, a prvalue is materialized and destroyed
// at the end of the full-expression; C4840 (level 4) only for a non-trivial
// copy or move constructor (observed). clang's -Wnon-pod-varargs error stays
// outside cl mode.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -Wmicrosoft-non-pod-varargs -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -DNO_ERRORS -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W4 /std:c++17 -DNO_ERRORS -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=W4 %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /W3 /std:c++17 -DNO_ERRORS -fsyntax-only -- %s 2>&1 | count 1

// W4: warning: non-portable use of class 'C' as an argument to a variadic function; its constructor and destructor are not called, a bitwise copy of the object is passed [-Wmicrosoft-non-pod-varargs]
// W4-NOT: class 'D'

struct D { int v; D(); ~D(); };                  // non-trivial destructor only
struct C { int v; C(); C(const C &); ~C(); };    // non-trivial copy
struct B { long long a, b; B(); B(const B &); }; // 16 bytes
struct M { int v; M(); M(M &&); };               // #mdecl

void f(int, ...);
extern "C" int printf(const char *, ...);
C mkc();

// 4 bytes: in a register, no copy constructor, the copy is not destroyed.
// CHECK-LABEL: define {{.*}}@"?g@@YAXXZ"
// CHECK-NOT: call {{.*}}@"??0C@@QEAA@AEBU0@@Z"
// CHECK: %[[CV:.*]] = load i32, ptr %{{.*}}
// CHECK-NOT: call {{.*}}@"??0C@@QEAA@AEBU0@@Z"
// CHECK: call void (i32, ...) @"?f@@YAXHZZ"(i32 noundef 1, i32 {{.*}}%[[CV]])
// CHECK: call void @"??1C@@QEAA@XZ"
// CHECK-NOT: @"??1C@@QEAA@XZ"
// CHECK: ret void
void g() {
  C c;
  f(1, c); // cl-warning {{non-portable use of class 'C'}} std-error {{cannot pass object of non-trivial type 'C'}}
}

// 16 bytes: a pointer to a bitwise copy, no copy constructor.
// CHECK-LABEL: define {{.*}}@"?h@@YAXXZ"
// CHECK-NOT: call {{.*}}@"??0B@@QEAA@AEBU0@@Z"
// CHECK: call void @llvm.memcpy{{.*}}(ptr {{.*}}%[[TMP:[^,]+]], ptr {{.*}}, i64 16, i1 false)
// CHECK-NOT: call {{.*}}@"??0B@@QEAA@AEBU0@@Z"
// CHECK: call void (i32, ...) @"?f@@YAXHZZ"(i32 noundef 1, ptr {{.*}}%[[TMP]])
void h() {
  B b;
  f(1, b); // cl-warning {{non-portable use of class 'B'}} std-error {{cannot pass object of non-trivial type 'B'}}
}

// A non-trivial destructor alone is silent; a prvalue is destroyed after the
// call, the copy of a glvalue never.
// CHECK-LABEL: define {{.*}}@"?k@@YAXXZ"
// CHECK: call void (i32, ...) @"?f@@YAXHZZ"(i32 noundef 1,
// CHECK-NOT: @"??1D@@QEAA@XZ"
// CHECK: call void (i32, ...) @"?f@@YAXHZZ"(i32 noundef 2,
// CHECK-NEXT: call void @"??1D@@QEAA@XZ"
// CHECK-NEXT: call void @"??1D@@QEAA@XZ"
// CHECK-NEXT: ret void
void k() {
  D d;
  f(1, d); // std-error {{cannot pass object of non-trivial type 'D'}}
  f(2, D()); // std-error {{cannot pass object of non-trivial type 'D'}}
}

// A prvalue of a non-trivially-copyable class: materialized, copied bitwise,
// destroyed after the call.
// CHECK-LABEL: define {{.*}}@"?m@@YAXXZ"
// CHECK: call void @"?mkc@@YA?AUC@@XZ"(ptr {{.*}}%[[T:[^)]+]])
// CHECK: call void @llvm.memcpy{{.*}}(ptr {{.*}}, ptr {{.*}}%[[T]], i64 4, i1 false)
// CHECK: call void (i32, ...) @"?f@@YAXHZZ"
// CHECK-NEXT: call void @"??1C@@QEAA@XZ"(ptr {{.*}}%[[T]])
void m() {
  f(1, mkc()); // cl-warning {{non-portable use of class 'C'}} std-error {{cannot pass object of non-trivial type 'C'}}
}

#ifndef NO_ERRORS
// The format checker sees the class, as for any other class argument.
void p(C c) {
  printf("%d", c); // cl-warning {{non-portable use of class 'C'}} cl-warning {{format specifies type 'int' but the argument has type 'C'}} std-error {{cannot pass non-trivial object of type 'C' to variadic function; expected type from format string was 'int'}}
}

// C4840 also in a constant-evaluated context (cl warns at both).
constexpr int cf(...) { return 1; }
struct L { int v; constexpr L() : v(1) {} constexpr L(const L &o) : v(o.v) {} };
constexpr int kc = cf(L{}); // cl-warning {{non-portable use of class 'L'}}
constexpr int kc2 = cf(kc ? L{} : L{}); // cl-warning {{non-portable use of class 'L'}}

// In a template the warning comes with an instantiation, as in cl (none for a
// template that is never instantiated).
template <class T> void a6(C c, T) { f(1, c); } // std-error {{cannot pass object of non-trivial type 'C'}}
template <class T> void a7(C c, T) { f(1, c); } // cl-warning {{non-portable use of class 'C'}} std-error 3 {{cannot pass object of non-trivial type 'C'}}
void usea7() { a7(C(), 1); a7(C(), 2L); } // cl-note {{in instantiation of function template specialization 'a7<int>' requested here}} std-note {{in instantiation of function template specialization 'a7<int>' requested here}} std-note {{in instantiation of function template specialization 'a7<long>' requested here}}
// Once per place and class type (cl: C4840 for 'C' and for 'B' on one line).
template <class T, class U> void a8(T t, U) { f(1, t); } // cl-warning {{non-portable use of class 'C'}} cl-warning {{non-portable use of class 'B'}} std-error 3 {{cannot pass object of non-trivial type}}
void usea8() { a8(C(), 1); a8(B(), 1); a8(C(), 2L); } // cl-note {{in instantiation of function template specialization 'a8<C, int>' requested here}} cl-note {{in instantiation of function template specialization 'a8<B, int>' requested here}} std-note {{in instantiation of function template specialization 'a8<C, int>' requested here}} std-note {{in instantiation of function template specialization 'a8<B, int>' requested here}} std-note {{in instantiation of function template specialization 'a8<C, long>' requested here}}

// Everything from one macro expansion is at one place, the macro name (cl:
// C4840 once for each expansion and class); outside macros every argument.
#define F2(a, b) f(1, a, b)
#define F4(a) F2(a, a); F2(a, a)
#define FN2(a) void fn1##a() { f(1, a); } void fn2##a() { f(1, a, a); }
extern C gc;
extern B gb;
void m1() { F2(gc, gc); } // cl-warning {{non-portable use of class 'C'}} std-error 2 {{cannot pass object of non-trivial type 'C'}}
void m2() { f(1, gc, gc); } // cl-warning 2 {{non-portable use of class 'C'}} std-error 2 {{cannot pass object of non-trivial type 'C'}}
void m3() { F4(gc); } // cl-warning {{non-portable use of class 'C'}} std-error 4 {{cannot pass object of non-trivial type 'C'}}
void m4() { F2(gc, gb); } // cl-warning {{non-portable use of class 'C'}} cl-warning {{non-portable use of class 'B'}} std-error {{cannot pass object of non-trivial type 'C'}} std-error {{cannot pass object of non-trivial type 'B'}}
void m5() { F2(gc, gc); F2(gc, gc); } // cl-warning 2 {{non-portable use of class 'C'}} std-error 4 {{cannot pass object of non-trivial type 'C'}}
FN2(gc) // cl-warning {{non-portable use of class 'C'}} std-error 3 {{cannot pass object of non-trivial type 'C'}}
template <class T> void m6(T t) { F4(t); } // cl-warning {{non-portable use of class 'C'}} std-error 4 {{cannot pass object of non-trivial type 'C'}}
void usem6() { m6(gc); } // cl-note {{in instantiation of function template specialization 'm6<C>' requested here}} std-note {{in instantiation of function template specialization 'm6<C>' requested here}}

// Deleted copy: an error, as in cl (C4839, C2280).
void q(M m) {
  f(1, m); // cl-error {{call to implicitly-deleted copy constructor of 'M'}} std-error {{call to implicitly-deleted copy constructor of 'M'}}
}
// cl-note@#mdecl {{copy constructor is implicitly deleted because 'M' has a user-declared move constructor}}
// std-note@#mdecl {{copy constructor is implicitly deleted because 'M' has a user-declared move constructor}}
#endif
