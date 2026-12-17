// With -fms-hashed-lambda-names lambdas are named as cl names them without its
// conforming lambda processor (/Zc:lambda-, the default below /std:c++20):
// <lambda_HASH> without a scope, where the hash covers the tokens of the body,
// the parameters and the mangled name of the function around the lambda. All
// names below were measured with cl 19.51 /std:c++17.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fms-hashed-lambda-names -Wno-everything -include %s -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fms-hashed-lambda-names -fdelayed-template-parsing -Wno-everything -include %s -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -Wno-everything -include %s -emit-llvm %s -o - | FileCheck %s --check-prefix=NUM
// Through a PCH, which keeps the names and what templates need to make them.
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fms-hashed-lambda-names -Wno-everything -x c++-header -emit-pch %s -o %t.pch
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.51 -fms-hashed-lambda-names -Wno-everything -include-pch %t.pch -emit-llvm %s -o - | FileCheck %s

// NUM-NOT: <lambda_{{[0-9a-f]+}}>
// NUM: <lambda_1>@?{{[0-9]}}??body@@YAXXZ@

#ifndef HEADER
#define HEADER
template <class T> void sink(T *) {}
#define USE(L) do { auto l = L; sink(&l); } while (0)
extern "C" int printf(const char *, ...);
int a;
struct S { int m; };
enum E { E1 };
typedef int I;
namespace N {
template <class T> struct V {};
namespace { struct Anon {}; }
}
template <class T, int K> class Y {};
template <class... T> struct Z {};

// The body: tokens without separators, literals by value.
inline void body() {
  USE([] {});
// CHECK-DAG: sink@V<lambda_62d2c62b8f5e34b51db678c4ae0efd69>@@
  USE([] {}); // The same text again.
// CHECK-DAG: sink@V<lambda_57afc7addc34351ef6cac772c090def0>@@
  USE([] {});
// CHECK-DAG: sink@V<lambda_f3c4f560d54d2a0fbc7ab39a0d151037>@@
  USE([] { ; });
// CHECK-DAG: sink@V<lambda_1450dba8fed9964f8df66f3fd1187ba2>@@
  USE([] { return 1; });
// CHECK-DAG: sink@V<lambda_9b5543d7ecde1bf14dde3a3e11197278>@@
  USE([] { return 0x2L; });
// CHECK-DAG: sink@V<lambda_7a57f24b29745599c3892b383dd77827>@@
  USE([] { return 'x'; });
// CHECK-DAG: sink@V<lambda_0f46ce4567382e80475160de49088a3c>@@
  USE([] { return 0xffffffffffffffff; });
// CHECK-DAG: sink@V<lambda_079ff2900687280fc780e8472b4525ea>@@
  USE([] { return 4294967295; });
// CHECK-DAG: sink@V<lambda_a13ac9ae277216b9ad5e542c26694aa3>@@
  USE([] { return 1.5f; });
// CHECK-DAG: sink@V<lambda_a65198ed8a36be3a6eb8ca35a65df55e>@@
  USE([] { return 123456789.0; });
// CHECK-DAG: sink@V<lambda_01ba754305de2931fe743a7b04b41816>@@
  USE([] { return "x"; });
// CHECK-DAG: sink@V<lambda_915811c267ac9e081e39fd9cd460f4e7>@@
  USE([] { return "a" "bc"; });
// CHECK-DAG: sink@V<lambda_b6d541cb8ea7b3399fba6d38df8e7482>@@
  USE([] { return "\0"; }); // Padded with a space, not a zero.
// CHECK-DAG: sink@V<lambda_4a92d33753fa337c493b3f33a1727cc2>@@
  USE([] { return L"wide"; });
// CHECK-DAG: sink@V<lambda_e60d00d6ba3869bb9a8447c821f72835>@@
  USE([] { return u"wide"; }); // The same text again.
// CHECK-DAG: sink@V<lambda_52e6203c83137b645135b50161cc8e2b>@@
  USE([] { return U"x"; });
// CHECK-DAG: sink@V<lambda_d47692c8a9400159a8f18595ea6f45b8>@@
  USE([] { return true ? nullptr : nullptr; });
// CHECK-DAG: sink@V<lambda_353b5c6a76000840e571dae330ef5580>@@
  USE([] { wchar_t w; __int64 i; _int64 j; unsigned long long k; });
// CHECK-DAG: sink@V<lambda_e9eb23c04e877950aaaaeaa39328f1cb>@@
  USE([] { int x = a >> 1; { x <<= 2; } return x ? x : -x; });
// CHECK-DAG: sink@V<lambda_72de3006df5940bacb5cd09b41aac4ca>@@
#define TWICE(X) X X
  USE([] { TWICE(a++;) /* comment */ });
// CHECK-DAG: sink@V<lambda_26679d9ff4f53e088fe909f9fd5c0c75>@@
  USE([] { return __LINE__; }); // Line 77: part of the hash.
// CHECK-DAG: sink@V<lambda_d8a2d73e979d50ea899f9aef957a1f7e>@@
  USE([] { printf("%d\n", a); });
// CHECK-DAG: sink@V<lambda_d45fd0f0c96de4b3799d459dde6e374d>@@
  int c = 0;
  USE([&] { return c; });
// CHECK-DAG: sink@V<lambda_b8d501ea88f9b74295be58a1afff7066>@@
  USE([=]() mutable { return ++c; });
// CHECK-DAG: sink@V<lambda_a105af05e7dcddfa385bac1f9b1adf28>@@
}

// The unnamed class of a typedef: an error when its name came after the hash.
typedef struct { int m() { return [] { return 1; }(); } } TD;
// CHECK-DAG: ??R<lambda_62c6e46fc58d6717a98f9f1142553d87>@@QEBA
typedef struct { int k = [] { return 2; }(); } TK;
// CHECK-DAG: ??R<lambda_2502e8f2afdcf01c1077cfe99c4e72b6>@@QEBA

// The parameters: type and name.
inline void params() {
  USE([](void) {});
// CHECK-DAG: sink@V<lambda_4584aed65fa1cbadfc02aa6c3d0d4c5f>@@
  USE([](int) {});
// CHECK-DAG: sink@V<lambda_11198b0a2e9aa0885f24a181596f6c0d>@@
  USE([](I n) {});
// CHECK-DAG: sink@V<lambda_abf8a1991859c286827f17741cd7b1f5>@@
  USE([](const int n, unsigned long long, long long *p) {});
// CHECK-DAG: sink@V<lambda_09551d390025bf71c37b1d10db1e24b5>@@
  USE([](S s, const S &r, S &&m, struct S *const p) {});
// CHECK-DAG: sink@V<lambda_6ad20560f262f4ac2e2814492efa5862>@@
  USE([](E e, const char *const *s, volatile const int *v) {});
// CHECK-DAG: sink@V<lambda_3316fc8e575df198843674b29a42013b>@@
  USE([](int x[3], int y[2][3], int (&z)[3]) {});
// CHECK-DAG: sink@V<lambda_9ae2d129d5db0bf4074af2b07ab4a47c>@@
  USE([](int S::*m) {});
// CHECK-DAG: sink@V<lambda_017883a688b7d602c45681d4b1a04c4a>@@
  USE([](decltype(nullptr)) {});
// CHECK-DAG: sink@V<lambda_c8c89ffd69432daa0b2eef52ce4a485e>@@
  USE([](N::V<N::V<S>> v, Y<S, -3> y, Z<int, char *> z) {});
// CHECK-DAG: sink@V<lambda_5837b1aeacfd55a47dfcd38a4ae4fa2a>@@
  USE([](N::V<const char *const> v, N::V<int &> r, N::V<const int> c) {});
// CHECK-DAG: sink@V<lambda_fe5de002cdd4b2298cca24470689451e>@@
  USE([](N::V<void (*)(int, S)> f, N::V<int[3]> e, N::V<E> t) {});
// CHECK-DAG: sink@V<lambda_f074cc98d0df57ef51e896a4a001cfca>@@
  USE([](N::Anon n) {});
// CHECK-DAG: sink@V<lambda_945afb7a1a573539a2a9fc5eea2a22e4>@@
  USE([](int n, ...) {});
// CHECK-DAG: sink@V<lambda_15269a7bd99253d76ffae62cdacc244b>@@
  USE([](auto x, const auto &y) {});
// CHECK-DAG: sink@V<lambda_b505c22cd93c50e0d66c21e0534ebd02>@@
}

// The owner: the function around the outermost lambda.
inline void nested() {
  USE([] { USE([] { USE([](int) {}); }); USE([] {}); });
// CHECK-DAG: sink@V<lambda_8d3e7013ab34d14450dba15b56726aa4>@@
}
struct C {
  C() { USE([] {}); }
// CHECK-DAG: sink@V<lambda_21a9db343556eca527b1181f5aeb8f9d>@@
  ~C() { USE([] {}); }
// CHECK-DAG: sink@V<lambda_782871b1239801b04fa7a8afa0cab565>@@
  void f() const { auto l = [] { static int s; ++s; }; sink(&l); l(); }
// CHECK-DAG: sink@V<lambda_3e49072ce7d3f2e0ed521e3d8dbe6527>@@
  static int g() { USE([] {}); return 0; }
// CHECK-DAG: sink@V<lambda_b5c8f9d65ff7a417018154c3d0645a6f>@@
  operator int() { USE([] {}); return 0; }
// CHECK-DAG: sink@V<lambda_46f9a272e2788098e130aba70ab7c594>@@
  int m = [] { return 7; }();
// CHECK-DAG: @"??R<lambda_b543f5f8a310976a578d92b5b0641d18>@@QEBA@XZ"
  void (*p)(int) = [](int) {};
// CHECK-DAG: @"??R<lambda_c63dd4dbfe254ac962cf938ec65385f6>@@QEBA@H@Z"
};
extern "C" inline void cfn() { USE([] {}); }
// CHECK-DAG: sink@V<lambda_f04a969be33a25897cc6e4dcd0580eb2>@@
inline auto deduced() { USE([] {}); return 1; }
// CHECK-DAG: sink@V<lambda_7a3b3c5748621b9d8320c4bf1647ec2a>@@
template <class T> void ft(T t) { USE([](T u) { T v; }); }
// CHECK-DAG: sink@V<lambda_af36a9c18cdd5160bd23cb3388d4be7c>@@
// CHECK-DAG: sink@V<lambda_69556798d82bf4bd5dcd9df4278ad0be>@@
template <class T> struct D {
  void f() { USE([] {}); }
// CHECK-DAG: sink@V<lambda_edc60ae7531b3539a23f1148fefdf10c>@@
  T m = [] { return T(); }();
// CHECK-DAG: @"??R<lambda_d0cdd9779504e454436c8f0eb57ac7f4>@@QEBA@XZ"
};
// The method of the instantiated class is emitted before its function is
// finished.
template <class T> void tlocal() {
  struct L { void m() { USE([] {}); } };
// CHECK-DAG: sink@V<lambda_d1c6e1cb0fd898a96a97f372061f277f>@@
  L().m();
}
// A class in a lambda: the function around the outermost lambda counts.
inline void inlambda() {
  [] {
    struct L {
      void m() { USE([] {}); }
      int k = [] { return 5; }();
    };
    L().m();
  }();
}
// CHECK-DAG: sink@V<lambda_c55f31480465e02a2ca749d00c1fc95a>@@
// CHECK-DAG: ??R<lambda_8fa88d821acf07363b1c5fff06c5d87e>@@QEBA
inline void local() {
  struct L { void m() { USE([] {}); } };
// CHECK-DAG: sink@V<lambda_d535abbdcd854decbac31e304a730638>@@
  // Without a name: <unnamed-tag>, the typedef and the variable come later.
  typedef struct { int m() { return [] { return 1; }(); } } T;
  T().m();
// CHECK-DAG: ??R<lambda_bf96f562051bd43eef68b3d6436b5a07>@@QEBA
  struct { int m() { return [] { return 1; }(); } } x;
  x.m();
// CHECK-DAG: ??R<lambda_750ecab6c52b3c0093777feebe3676df>@@QEBA
  L().m();
}


// cl writes the type of a static local initialized with a lambda as <lambda>,
// here without a scope too.
inline void statics() {
  static auto l = [] {};
  sink(&l);
}
// CHECK-DAG: @"?l@?1??statics@@YAXXZ@4V<lambda>@@A" =

// CHECK-DAG: @"?s@?1???R<lambda_3e49072ce7d3f2e0ed521e3d8dbe6527>@@QEBA@XZ@4HA" = linkonce_odr
#else

// A lambda cl names after the path of the source file keeps its numbered
// name: no other translation unit can have it.
void not_inline() { USE([] {}); }
// CHECK-DAG: sink@V<lambda_1>@?{{[0-9]}}??not_inline@@YAXXZ@@@

// So does one in a generic lambda, whose instantiation order can differ.
inline void generic() {
  auto g = [](auto x) { USE([] {}); };
  g(1);
  g('c');
}
// CHECK-DAG: sink@V<lambda_1>@?{{[0-9]}}???$?RH@<lambda_{{[0-9a-f]+}}>@@
// CHECK-DAG: sink@V<lambda_1>@?{{[0-9]}}???$?RD@<lambda_{{[0-9a-f]+}}>@@

void use() {
  body(); params(); nested(); cfn(); deduced(); local();
  C c; c.f(); C::g(); (void)(int)c;
  statics(); generic(); TD().m(); TK(); tlocal<int>(); inlambda();
  ft(1); ft(S());
  D<int> d; d.f();
}
#endif
