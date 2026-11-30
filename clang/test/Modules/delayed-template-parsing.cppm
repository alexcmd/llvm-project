// REQUIRES: x86-registered-target
// Late parsed function templates of named modules (cl 19.44 rejects modules with
// /Zc:twoPhase-, C1214). The tokens are read in the module file whose record
// they are in: m2 has used a template of m1, so they were in the record of m2
// too, and were read there as if it were m1 (assertion). With a reduced BMI a
// declaration that was left out was referred to (assertion).

// RUN: rm -rf %t && split-file %s %t && cd %t

// Plain clang.
// RUN: %clang_cc1 -std=c++20 -fdelayed-template-parsing -emit-module-interface m1.cppm -o m1.pcm
// RUN: %clang_cc1 -std=c++20 -fdelayed-template-parsing -emit-module-interface -fprebuilt-module-path=. m2.cppm -o m2.pcm
// RUN: %clang_cc1 -std=c++20 -fdelayed-template-parsing -fsyntax-only -verify -fprebuilt-module-path=. use2.cpp
// RUN: %clang_cc1 -std=c++20 -fdelayed-template-parsing -fsyntax-only -verify -fprebuilt-module-path=. impl.cpp

// The names declared in a function are visible.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /interface /clang:-fprebuilt-module-path=. /clang:-fno-modules-reduced-bmi /clang:-fmodule-output=m1.pcm /c /Fom1.obj /TP -- m1.cppm
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /interface /clang:-fprebuilt-module-path=. /clang:-fno-modules-reduced-bmi /clang:-fmodule-output=m2.pcm /c /Fom2.obj /TP -- m2.cppm
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /clang:-fprebuilt-module-path=. /Zs -- use.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /clang:-fprebuilt-module-path=. /Zs -- impl.cpp

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /interface /clang:-fprebuilt-module-path=. /clang:-fmodules-reduced-bmi /clang:-fmodule-output=m1.pcm /c /Fom1.obj /TP -- m1.cppm
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /interface /clang:-fprebuilt-module-path=. /clang:-fmodules-reduced-bmi /clang:-fmodule-output=m2.pcm /c /Fom2.obj /TP -- m2.cppm
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /clang:-fprebuilt-module-path=. /Zs -- use.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /std:c++20 /Zc:twoPhase- -Werror /clang:-fprebuilt-module-path=. /Zs -- impl.cpp

//--- m1.cppm
module;
template <class T> struct G {
  int f(T t) {
    int in_g = t;
    return in_g;
  }
};
template <class T> int unused(T t) {
  int in_unused = t;
  return in_unused;
}
export module m1;
export template <class T> int fa(T t) {
  int in_fa = t;
  return in_fa;
}
export using ::G;
//--- m2.cppm
export module m2;
export import m1;
export template <class T> int fb(T t) {
  int in_fb = fa(t);
  return in_fb;
}
export inline int q() { return fa(2L) + fb(2); }
//--- use.cpp
// expected-no-diagnostics
import m2;
int use() {
  G<int> g;
  return g.f(1) + fa(1) + fb(1) + q();
}
//--- use2.cpp
// expected-no-diagnostics
import m2;
int use() { return fa(1) + fb(1) + q(); }
//--- impl.cpp
// expected-no-diagnostics
module m2;
int impl() { return fa(1) + fb('c') + q(); }
