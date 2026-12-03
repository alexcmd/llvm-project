// Discriminators (?N) of local statics in the Microsoft ABI: the number of the
// scope that declares the static, counted from the start of the function body.
// Expected names are what MSVC 19.44 produces for the same code.
//
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,MSVC
// An alias-declaration before the classes must not change any name: a TU that
// sees one and a TU that does not must agree on the COMDAT names.
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-llvm -o - %s -DALIAS | FileCheck %s --check-prefixes=CHECK,MSVC
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-llvm -o - %s -fclang-abi-compat=23 | FileCheck %s --check-prefixes=CHECK,COMPAT23
// RUN: %clang_cc1 -std=c++20 -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -fms-compatibility-version=19.44 -triple x86_64-pc-windows-msvc -emit-llvm -o - %s -fclang-abi-compat=23 -DALIAS | FileCheck %s --check-prefixes=CHECK,COMPAT23
// Itanium numbers local statics by name, the alias must not matter there either.
// RUN: %clang_cc1 -std=c++20 -fcxx-exceptions -fexceptions -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=ITANIUM
// RUN: %clang_cc1 -std=c++20 -fcxx-exceptions -fexceptions -triple x86_64-linux-gnu -emit-llvm -o - %s -DALIAS | FileCheck %s --check-prefix=ITANIUM

int g();

#ifdef ALIAS
template <int N> struct S {};
using A = S<32>;
namespace N { using B = int; }
#endif

// Class at namespace scope: blocks of its members count from the body.
// CHECK-DAG: @"?a@?1??f@P@@SAHXZ@4HA"
// CHECK-DAG: @"?b@?4??f@P@@SAHXZ@4HA"
// ITANIUM-DAG: @_ZZN1P1fEvE1a
// ITANIUM-DAG: @_ZZN1P1fEvE1b
struct P {
  static int f() {
    static int a = g();
    if (g()) { static int b = g(); return b; }
    return a;
  }
};

// Alias-declarations and friend declarations inside the class.
// MSVC-DAG: @"?b@?4??f@PA@@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?5??f@PA@@SAHXZ@4HA"
struct PA {
  using U = int;
  friend int fr();
  static int f() {
    if (g()) { static int b = g(); return b; }
    return 0;
  }
};

// Same class in a namespace that contains an alias-declaration (ALIAS).
// CHECK-DAG: @"?b@?4??f@P@N@@SAHXZ@4HA"
namespace N {
struct P {
  static int f() {
    if (g()) { static int b = g(); return b; }
    return 0;
  }
};
} // namespace N

// Class template, nested class of a class template, class template in a
// namespace: MSVC numbers their members like the members of P.
// CHECK-DAG: @"?a@?1??f@?$T@H@@SAHXZ@4HA"
// MSVC-DAG: @"?b@?4??f@?$T@H@@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?5??f@?$T@H@@SAHXZ@4HA"
// ITANIUM-DAG: @_ZZN1TIiE1fEvE1b
template <class X> struct T {
  static int f() {
    static int a = g();
    if (g()) { static int b = g(); return b; }
    return a;
  }
  struct I {
    static int f() {
      if (g()) { static int b = g(); return b; }
      return 0;
    }
  };
};
// MSVC-DAG: @"?b@?4??f@I@?$T@H@@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?5??f@I@?$T@H@@SAHXZ@4HA"
namespace N {
template <class X> struct T {
  static int f() {
    if (g()) { static int b = g(); return b; }
    return 0;
  }
};
} // namespace N
// MSVC-DAG: @"?b@?4??f@?$T@H@N@@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?5??f@?$T@H@N@@SAHXZ@4HA"

// Local class: its members count from their own body too.
// MSVC-DAG: @"?b@?4??h@L@?1??lc@@YAHXZ@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?6??h@L@?1??lc@@YAHXZ@SAHXZ@4HA"
inline int lc() {
  struct L {
    static int h() {
      if (g()) { static int b = g(); return b; }
      return 0;
    }
  };
  return L::h();
}
// MSVC-DAG: @"?b@?4??h@L@?4??lcb@@YAHXZ@SAHXZ@4HA"
// COMPAT23-DAG: @"?b@?9??h@L@?4??lcb@@YAHXZ@SAHXZ@4HA"
inline int lcb() {
  if (g()) {
    struct L {
      static int h() {
        if (g()) { static int b = g(); return b; }
        return 0;
      }
    };
    return L::h();
  }
  return 0;
}

// An alias-declaration in a function body used to restart the numbering of
// the body and gave both statics the same name.
// CHECK-DAG: @"?x@?4??fa@@YAHXZ@4HA"
// CHECK-DAG: @"?x@?7??fa@@YAHXZ@4HA"
// ITANIUM-DAG: @_ZZ2favE1x
// ITANIUM-DAG: @_ZZ2favE1x_0
inline int fa() {
  if (g()) { static int x = g(); return x; }
  using U = int;
  if (g()) { static int x = g() + 1; return x; }
  return 0;
}

// 'while' takes one number for the condition and the body, like 'for'.
// MSVC-DAG: @"?y@?3??wh@@YAHXZ@4HA"
// MSVC-DAG: @"?q@?6??wh@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?4??wh@@YAHXZ@4HA"
// COMPAT23-DAG: @"?q@?7??wh@@YAHXZ@4HA"
inline int wh() {
  while (g()) { static int y = g(); if (g()) return y; }
  { static int q = g(); return q; }
}
// MSVC-DAG: @"?y@?2??whs@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?3??whs@@YAHXZ@4HA"
inline int whs() {
  while (g()) static int y = g();
  return 0;
}

// A C++ handler takes one number for the exception-declaration and the block.
// MSVC-DAG: @"?x@?2??tc@@YAHXZ@4HA"
// MSVC-DAG: @"?y@?3??tc@@YAHXZ@4HA"
// MSVC-DAG: @"?z@?6??tc@@YAHXZ@4HA"
// MSVC-DAG: @"?q@?9??tc@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?4??tc@@YAHXZ@4HA"
// COMPAT23-DAG: @"?z@?8??tc@@YAHXZ@4HA"
inline int tc() {
  try { static int x = g(); return x; }
  catch (int e) { static int y = g(); if (g()) return y + e; }
  catch (...) { static int z = g(); if (g()) return z; }
  { static int q = g(); return q; }
}
// MSVC-DAG: @"?y@?3??ftb@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?4??ftb@@YAHXZ@4HA"
inline int ftb() try { static int x = g(); return x; } catch (...) { static int y = g(); return y; }

#ifdef _WIN32
// __except takes one number for the filter and the block.
// MSVC-DAG: @"?x@?2??se@@YAHXZ@4HA"
// MSVC-DAG: @"?y@?5??se@@YAHXZ@4HA"
// MSVC-DAG: @"?q@?8??se@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?6??se@@YAHXZ@4HA"
// COMPAT23-DAG: @"?q@?9??se@@YAHXZ@4HA"
inline int se() {
  __try { static int x; if (g()) return x++; }
  __except (1) { static int y; if (g()) return y++; }
  { static int q; return q++; }
}
#else
inline int se() { return 0; }
#endif

// A range-based for takes two more numbers than a for.
int arr[3];
// MSVC-DAG: @"?y@?5??rf@@YAHXZ@4HA"
// MSVC-DAG: @"?q@?8??rf@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?3??rf@@YAHXZ@4HA"
// COMPAT23-DAG: @"?q@?6??rf@@YAHXZ@4HA"
inline int rf() {
  for (int i : arr) { static int y = g(); if (g()) return y + i; }
  { static int q = g(); return q; }
}
// MSVC-DAG: @"?y@?4??rfs@@YAHXZ@4HA"
// COMPAT23-DAG: @"?y@?2??rfs@@YAHXZ@4HA"
inline int rfs() {
  for (int i : arr) static int y = g();
  return 0;
}
// CHECK-DAG: @"?y@?3??fo@@YAHXZ@4HA"
inline int fo() {
  for (int i = 0; i < g(); ++i) { static int y = g(); return y; }
  return 0;
}

int use() {
  return P::f() + PA::f() + N::P::f() + T<int>::f() + T<int>::I::f() +
         N::T<int>::f() + lc() + lcb() + fa() + wh() + whs() + tc() + ftb() +
         se() + rf() + rfs() + fo();
}
