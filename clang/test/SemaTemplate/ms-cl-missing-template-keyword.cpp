// CL-TEMPLATE-KEYWORD: cl 14.51 takes 'name<...>' of an unknown specialization as a template without 'template': silent after '.' and '->', in a function body by default and for 'typename S<T>::R<int>' outside; an error with /permissive- after '::' in a body, and always for 'typename T::R<int>'.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -std=c++17 \
// RUN:   -fms-extensions -fms-compatibility -fms-cl-rules \
// RUN:   -fdelayed-template-parsing -fsyntax-only -verify=type %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -std=c++17 \
// RUN:   -fms-extensions -fms-compatibility -fms-cl-rules -fsyntax-only \
// RUN:   -verify=type,strict %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -std=c++17 \
// RUN:   -fms-extensions -fms-compatibility -fsyntax-only \
// RUN:   -verify=ext %s -DEXT

template <class T> struct S {
  template <class U> static int f() { return 1; }
  template <int N> static int n(int k) { return N + k; }
  template <class U> struct R { static const int k = 1; };
};

struct X {
  int v = 5;
  template <int N> int g(int k) { return N * 10 + k; }
  template <int N> int g() { return N; }
  template <int N, int M> int g2(int k) { return N * M + k; }
  template <class U> int t() { return 1; }
  template <class U> int operator+(U) { return 5; }
  template <int N> static int gs(int k) { return N + k; }
  template <class U> static int sf() { return 1; }
};

#ifndef EXT
template <int N, class T> int object(T s) {
  T *p = &s;
  const int n = 4;
  return s.g<3>(1) + s.g<3>() + p->g<N>(1) + s.g<n>(1) + s.g2<2, 3>(1) +
         s.t<int>() + p->t<int>() + s.operator+<int>(1) +
         T::gs<3>(1) + S<T>::n<N>(1) + s.g<N + 1>(1) + s.g<sizeof(T)>(1) +
         s.g<(3)>();
}

template <class T> int scope(T s) {
  int a = S<T>::f<int>();         // strict-error {{use 'template' keyword to treat 'f'}}
  int b = T::sf<int>();           // strict-error {{use 'template' keyword to treat 'sf'}}
  typename S<T>::R<int> r;        // strict-error {{use 'template' keyword to treat 'R'}}
  return a + b + r.k;
}

// CL-TEMPLATE-KEYWORD: these stay comparisons.
template <class T> bool compare(T s, T u) {
  int b = 2, c = 3;
  bool r = s.v < b && u.v > (c);
  return r;
}

template <class T> int alias(typename S<T>::R<int> *); // cl.exe: silent in every mode
template <class T> int param(typename T::R<int> *);    // type-error {{use 'template' keyword to treat 'R'}}

int use(X x) { return object<2>(x) + scope(x) + compare(x, x); }
#else
template <class T> int scope(T s) {
  return S<T>::template f<int>() + S<T>::f<int>(); // ext-warning {{use 'template' keyword to treat 'f'}}
}
#endif
