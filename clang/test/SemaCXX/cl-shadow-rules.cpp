// The cl rules for C4456/C4457/C4458/C4459 that differ from -Wshadow (cl 19.44
// and 19.51 observed, /W4; found by the UE 5.8 build, which has /we4456
// /we4458 /we4459):
// CL-SHADOW-LOCAL-CLASS: in a member function of a local class a local hides
//   only the members declared in that class (not those of a base, of the
//   class of the enclosing member function or of an enclosing local class); a
//   parameter also hides base members and any static data member.
// CL-SHADOW-MEMBER: a non-static data member is not hidden in a friend
//   function defined in the class.
// CL-SHADOW-TEMPLATE: a templated function is diagnosed when its body is
//   instantiated, once, never at the definition alone; a parameter of a
//   function template (also a member template, also defined out of line) is
//   never diagnosed.
// Every line marked for the cl prefix below is a line cl warns on, every other line one cl
// is silent on. Without -fms-cl-rules nothing changes (std).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -fsyntax-only -Wshadow -Wno-shadow-field-in-constructor-modified -verify=cl -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -fsyntax-only -Wshadow -verify=std -verify-ignore-unexpected=note %s

int glob;
struct Pub { int pub; static int spub; protected: int prot; private: int priv; };

// Members of a base class: any access, direct or indirect base.
struct D1 : Pub {
  int own;
  void f() { int pub = 0; } // cl-warning {{declaration shadows a field of 'Pub'}}
  void g() { int priv = 0; } // cl-warning {{declaration shadows a field of 'Pub'}}
  void h() { int spub = 0; } // cl-warning {{declaration shadows a static data member of 'Pub'}}
  void i(int prot) {} // cl-warning {{declaration shadows a field of 'Pub'}}
};
struct D2 : D1 { void f() { int priv = 0; } }; // cl-warning {{declaration shadows a field of 'Pub'}}

// CL-SHADOW-LOCAL-CLASS: a local of a member function of a local class hides
// only the members declared in that class; a parameter also those of a base.
void fn() {
  struct L : Pub {
    int own;
    void a() { int pub = 0; }
    void b() { int priv = 0; }
    void c() { int spub = 0; }
    void d() { int own = 0; } // cl-warning {{declaration shadows a field of 'L'}} std-warning {{declaration shadows a field of 'L'}}
    void e(int pub) {} // cl-warning {{declaration shadows a field of 'Pub'}}
    void f(int spub) {} // cl-warning {{declaration shadows a static data member of 'Pub'}}
    void g(int own) {} // cl-warning {{declaration shadows a field of 'L'}} std-warning {{declaration shadows a field of 'L'}}
    void h() { int glob = 0; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
    void i(int p) { { int p = 0; } } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
  };
  struct A { int a;
    struct B { void f() { int a = 0; } }; // std-warning {{declaration shadows a field of 'A'}}
    struct N : Pub { void f() { int pub = 0; } };
  };
}
struct M {
  int m; static int sm;
  void meth() {
    struct L {
      void a() { int m = 0; } // std-warning {{declaration shadows a field of 'M'}}
      void b() { int sm = 0; } // std-warning {{declaration shadows a static data member of 'M'}}
      void c(int m) {} // std-warning {{declaration shadows a field of 'M'}}
      void d(int sm) {} // cl-warning {{declaration shadows a static data member of 'M'}} std-warning {{declaration shadows a static data member of 'M'}}
    };
  }
  // CL-SHADOW-MEMBER: a friend defined in the class has no 'this'.
  friend void fr1() { int m = 0; } // std-warning {{declaration shadows a field of 'M'}}
  friend void fr2(int m) {} // std-warning {{declaration shadows a field of 'M'}}
  friend void fr3() { int sm = 0; } // cl-warning {{declaration shadows a static data member of 'M'}} std-warning {{declaration shadows a static data member of 'M'}}
  friend void fr4(int sm) {} // cl-warning {{declaration shadows a static data member of 'M'}} std-warning {{declaration shadows a static data member of 'M'}}
  struct In {
    void f() { int m = 0; } // cl-warning {{declaration shadows a field of 'M'}} std-warning {{declaration shadows a field of 'M'}}
    void g(int sm) {} // cl-warning {{declaration shadows a static data member of 'M'}} std-warning {{declaration shadows a static data member of 'M'}}
  };
};

// CL-SHADOW-TEMPLATE: a templated function warns when it is instantiated,
// once; a parameter of a function template never does.
template <class U> struct NI : Pub {
  int own;
  void a() { int own = 0; } // std-warning {{declaration shadows a field of 'NI<U>'}}
  void b(int own) {} // std-warning {{declaration shadows a field of 'NI<U>'}}
  void c() { int pub = 0; }
  void d() { int glob = 0; } // std-warning {{declaration shadows a variable in the global namespace}}
  void e(int p) { { int p = 1; } } // std-warning {{declaration shadows a local variable}}
};
template <class U> struct IN : Pub {
  int own;
  void unused() { int own = 0; int glob = 0; } // std-warning {{declaration shadows a field of 'IN<U>'}} std-warning {{declaration shadows a variable in the global namespace}}
  void a() { int own = 0; } // cl-warning {{declaration shadows a field of 'IN<U>'}} std-warning {{declaration shadows a field of 'IN<U>'}}
  void b(int own) {} // cl-warning {{declaration shadows a field of 'IN<U>'}} std-warning {{declaration shadows a field of 'IN<U>'}}
  void c() { int glob = 0; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
  void d(int glob) {} // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
  void e() { int pub = 0; } // cl-warning {{declaration shadows a field of 'Pub'}}
};
void useIN() { IN<int> x; x.a(); x.b(1); x.c(); x.d(1); x.e(); IN<long> y; y.a(); }
template <class T> void ft_ni(T t) { int glob = 0; { int t = 0; } } // std-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a local variable}}
template <class T> void ft1(T t) { int glob = 0; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
template <class T> void ft2(T t) { { int t = 0; } } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
template <class T> void ft3(T t) { int l = 0; { int l = 1; } } // cl-warning {{declaration shadows a local variable}} std-warning {{declaration shadows a local variable}}
template <class T> void ft4(T glob) {} // std-warning {{declaration shadows a variable in the global namespace}}
template <class T> void ft5(int glob, T t) {} // std-warning {{declaration shadows a variable in the global namespace}}
template <class T> void ft6(T t) { T glob = t; } // cl-warning {{declaration shadows a variable in the global namespace}} std-warning {{declaration shadows a variable in the global namespace}}
void useFT() { ft1(1); ft1(1.0); ft2(1); ft3(1); ft4(1); ft5(1, 1); ft6(1); }
struct MT : Pub {
  int own; static constexpr int Flags = 1;
  template <class T> void ni(T t) { int own = 0; int glob = 0; } // std-warning {{declaration shadows a field of 'MT'}} std-warning {{declaration shadows a variable in the global namespace}}
  template <class T> void a(T t) { int own = 0; } // cl-warning {{declaration shadows a field of 'MT'}} std-warning {{declaration shadows a field of 'MT'}}
  template <class T> void b(T own) {} // std-warning {{declaration shadows a field of 'MT'}}
  template <class T> void c(int own, T t) {} // std-warning {{declaration shadows a field of 'MT'}}
  template <class T> void d(T t) { int priv = 0; } // cl-warning {{declaration shadows a field of 'Pub'}}
  template <class T> void e(T pub, int priv) {}
  template <class T> MT(const T *o) { if (o) { int priv = 0; } }
  template <class T> int Run(int Flags, T &&cb);
  int Run2(int Flags);
};
template <class T> int MT::Run(int Flags, T &&cb) { return Flags; } // std-warning {{declaration shadows a static data member of 'MT'}}
int MT::Run2(int Flags) { return Flags; } // cl-warning {{declaration shadows a static data member of 'MT'}} std-warning {{declaration shadows a static data member of 'MT'}}
void useMT(MT &m) { m.a(1); m.b(1); m.c(1, 1); m.d(1); m.e(1, 1); m.Run(1, 2); }

// UE 5.8, TypedElementDataStorageInterface.h: a parameter of an out-of-line
// member template against a static data member of a class template base.
struct Root {};
template <class Base> struct Cap : Base { static constexpr int CFlags = 1; };
struct Core : Cap<Cap<Root>> {
  template <class F> int Run(int CFlags, F &&cb);
  int Run3(int CFlags) { return CFlags; } // cl-warning {{declaration shadows a static data member of 'Cap<Cap<Root>>'}}
};
template <class F> int Core::Run(int CFlags, F &&cb) { return CFlags; }
void useCore(Core &c) { c.Run(1, 2); }

template <class T> void tf(T t) {
  struct L : Pub { int own;
    void a() { int pub = 0; }
    void b() { int own = 0; } // cl-warning {{declaration shadows a field of 'L'}} std-warning {{declaration shadows a field of 'L'}}
    void c(int pub) {} // cl-warning {{declaration shadows a field of 'Pub'}}
  };
  L l; l.a(); l.b(); l.c(1);
}
void useTF() { tf(1); }
