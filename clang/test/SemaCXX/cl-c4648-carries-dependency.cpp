// CL-C4648: cl 19.51 (observed) ignores [[carries_dependency]] with C4648
// (level 3), each one in the source, wherever it is.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W2 -Xclang -verify=none -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /W3 /wd4648 -Xclang -verify=none -- %s

// none-no-diagnostics

[[carries_dependency]] int *c1(int *); // cl-warning {{'carries_dependency' attribute ignored}}
int *c1(int *);
void c2([[carries_dependency]] int *); // cl-warning {{'carries_dependency' attribute ignored}}
void c2(int *);
[[carries_dependency]] int c4, c4b; // cl-warning {{'carries_dependency' attribute ignored}}
struct [[carries_dependency]] S { // cl-warning {{'carries_dependency' attribute ignored}}
  [[carries_dependency]] int *m(); // cl-warning {{'carries_dependency' attribute ignored}}
  [[carries_dependency]] int a; // cl-warning {{'carries_dependency' attribute ignored}}
};
void c6(int *x [[carries_dependency]]); // cl-warning {{'carries_dependency' attribute ignored}}
typedef int T1 [[carries_dependency]]; // cl-warning {{'carries_dependency' attribute ignored}}
enum [[carries_dependency]] E {}; // cl-warning {{'carries_dependency' attribute ignored}}
[[carries_dependency]] int *c9(int *p) { return p; } // cl-warning {{'carries_dependency' attribute ignored}}
int [[carries_dependency]] c10(); // cl-warning {{'carries_dependency' attribute ignored}}
int * [[carries_dependency]] c11(); // cl-warning {{'carries_dependency' attribute ignored}}
template <class T> [[carries_dependency]] T *c12(T *p) { return p; } // cl-warning {{'carries_dependency' attribute ignored}}
using T3 [[carries_dependency]] = int; // cl-warning {{'carries_dependency' attribute ignored}}
void u(int *p) {
  [[carries_dependency]] int x = 0; // cl-warning {{'carries_dependency' attribute ignored}}
  c12(p);
  c12(&x);
}
