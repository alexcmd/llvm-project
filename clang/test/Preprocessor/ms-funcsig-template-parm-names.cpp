// __FUNCSIG__ of a function template that is not instantiated names each type
// parameter as its own list does (cl 14.51: "T __cdecl tf(T)", and "T *,U &"
// for the member of a class template), not "type-parameter-<depth>-<index>".
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /EHsc /std:c++20 -- tf.cpp 2>&1 | FileCheck --check-prefix=TF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /EHsc /std:c++20 -- member.cpp 2>&1 | FileCheck --check-prefix=MEMBER %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /EHsc /std:c++20 -- order.cpp 2>&1 | FileCheck --check-prefix=ORDER %s

// TF: T __cdecl tf(T)
// TF-NOT: type-parameter

// MEMBER: void __cdecl {{.*}}::f(T *,U &)
// MEMBER-NEXT: void __cdecl {{.*}}::g(V,T)
// MEMBER-NOT: type-parameter

// Another template's parameter of the same position was declared first.
// ORDER: T __cdecl tf(T)
// ORDER-NOT: type-parameter

//--- tf.cpp
template <class T> T tf(T t) {
#pragma message(__FUNCSIG__)
  return t;
}

//--- member.cpp
template <class T, class U> struct X {
  void f(T*, U&);
  template <class V> void g(V, T);
};
template <class T, class U> void X<T, U>::f(T*, U&) {
#pragma message(__FUNCSIG__)
}
template <class T, class U> template <class V> void X<T, U>::g(V, T) {
#pragma message(__FUNCSIG__)
}

//--- order.cpp
template <class A> void first(A);
template <class T> T tf(T t) {
#pragma message(__FUNCSIG__)
  return t;
}
