// CL-VOID-CAST-OVERLOAD: cl 19.51 accepts an unresolved overload set as the
// operand of a cast to cv void and drops it: no reference to any candidate
// and no instantiation in its object (observed: (void)&f, (void)f,
// static_cast<void>(&f), void(&f), (const void)&f, member functions,
// /permissive-, /std:c++14 to latest). As in <sanitizer/dfsan_interface.h>
// (extern "C" dfsan_set_label plus a template). Elsewhere it stays an error.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++17 -fsyntax-only -verify=std %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -fms-cl-rules -std=c++17 -fsyntax-only -verify=std %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++17 -emit-llvm -o - %s | FileCheck %s --implicit-check-not=cand_

// cl-no-diagnostics

extern "C" void cand_c(int);                  // #c1
template <class T> void cand_c(T, int);       // #c2

void cand_nn(int);                            // #nn1
void cand_nn(double);                         // #nn2

template <class T> void cand_tt(T) {}         // #tt1
template <class T> void cand_tt(T, int) {}    // #tt2

struct S {
  void cand_m(int);                           // #m1
  void cand_m(double);                        // #m2
  static void cand_s(int);                    // #s1
  static void cand_s(double);                 // #s2
};

template <class T> void keep_t(T);

// CHECK-LABEL: define {{.*}}@"?g@@YAXXZ"
void g() {
  (void)&cand_c;              // std-error {{address of overloaded function 'cand_c' cannot be cast to type 'void'}}
                              // std-note@#c1 {{candidate}}
                              // std-note@#c2 {{candidate}}
  (void)cand_nn;              // std-error {{address of overloaded function 'cand_nn' cannot be cast to type 'void'}}
                              // std-note@#nn1 {{candidate}}
                              // std-note@#nn2 {{candidate}}
  static_cast<void>(&cand_tt); // std-error {{address of overloaded function 'cand_tt' cannot be static_cast to type 'void'}}
                              // std-note@#tt1 {{candidate}}
                              // std-note@#tt2 {{candidate}}
  (const void)&S::cand_m;     // std-error {{address of overloaded function 'cand_m' cannot be cast to type 'const void'}}
                              // std-note@#m1 {{candidate}}
                              // std-note@#m2 {{candidate}}
  (void(&S::cand_s));         // std-error {{address of overloaded function 'cand_s' cannot be cast to type 'void'}}
                              // std-note@#s1 {{candidate}}
                              // std-note@#s2 {{candidate}}
  // Resolved by explicit template arguments: the standard path in both modes.
  (void)&keep_t<int>;
}
// CHECK: ret void
// CHECK-NEXT: }

// Inside a template, instantiated.
template <class T> void h() {
  (void)&cand_nn;             // std-error {{address of overloaded function 'cand_nn' cannot be cast to type 'void'}}
                              // std-note@#nn1 {{candidate}}
                              // std-note@#nn2 {{candidate}}
}
template void h<int>();
