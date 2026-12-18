// B13: cl /Zc:forScope- (clang-cl passes -fms-old-for-scope): a variable of a
// for-init-statement stays visible after the loop, to the end of the enclosing
// scope, and hides a variable of that name declared there before.
// RUN: %clang_cc1 -std=c++14 -fms-compatibility -fms-old-for-scope -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++14 -fms-compatibility -fsyntax-only -verify=std %s
// expected-no-diagnostics

int after() {
  for (int i = 0; i < 3; ++i) {
  }
  return i; // std-error {{use of undeclared identifier 'i'}}
}

int hides() {
  long i = 5;
  for (int i = 0; i < 3; ++i) {
  }
  int *p = &i; // std-error {{cannot initialize a variable of type 'int *' with an rvalue of type 'long *'}}
  return *p;
}

int twice() {
  for (int i = 0; i < 3; ++i) {
  }
  for (int i = 0; i < 3; ++i) {
  }
  return i; // std-error {{use of undeclared identifier 'i'}}
}

int nested() {
  {
    for (int j = 0; j < 3; ++j) {
    }
  }
  int j = 2; // not a redefinition: the loop's j ended with the block
  return j;
}

int rangeFor() {
  int a[2] = {1, 2};
  int s = 0;
  for (int v : a)
    s += v;
  int v = s; // a range-based for keeps its own scope
  return v;
}
