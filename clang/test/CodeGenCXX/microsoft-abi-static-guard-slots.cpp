// Guard slots of static locals as MSVC 2015 and later number them: the N of
// ?$TSS<N> (/Zc:threadSafeInit) and the bit in ??_B / ??__J. The expected names
// were observed with cl 19.44 (x64 and x86 give the same numbers).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fexceptions -fcxx-exceptions -emit-llvm %s -o - | FileCheck %s --check-prefixes=TS,CHECK
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fexceptions -fcxx-exceptions -emit-llvm %s -o - | FileCheck %s --check-prefixes=TS,CHECK
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fexceptions -fcxx-exceptions -fno-threadsafe-statics -emit-llvm %s -o - | FileCheck %s --check-prefixes=NTS,CHECK
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fexceptions -fcxx-exceptions -fno-threadsafe-statics -emit-llvm %s -o - | FileCheck %s --check-prefixes=NTS,CHECK
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fexceptions -fcxx-exceptions -fclang-abi-compat=23 -emit-llvm %s -o - | FileCheck %s --check-prefix=C23

namespace std {
template <class E> class initializer_list {
  const E *b, *e;
public:
  constexpr initializer_list() : b(nullptr), e(nullptr) {}
  constexpr unsigned long long size() const { return e - b; }
};
template <class T> struct tuple_size;
template <unsigned long long I, class T> struct tuple_element;
}

int g(int);
struct R { int *begin(); int *end(); };
struct CD { constexpr CD(int x) : v(x) {} ~CD(); int v; };
struct RA { const int &r; };

// A constant-initialized static takes no slot.
// TS-DAG: @"?$TSS0@?1??k1@@YAHH@Z@4HA" = linkonce_odr global i32 0
// C23-DAG: @"?$TSS1@?1??k1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int k1(int c) { static int a = 1; static int b = g(2); return ++a + b + c; }

// A constant initializer with a destructor to register takes one.
// TS-DAG: @"?$TSS0@?1??k2@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1??k2@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int k2(int c) { static CD a(1); static int b = g(2); return a.v + b + c; }

// A range-based for takes one slot with /Zc:threadSafeInit, none with
// /Zc:threadSafeInit-.
// TS-DAG: @"?$TSS1@?1??q2@@YAHH@Z@4HA" = linkonce_odr global i32 0
// C23-DAG: @"?$TSS0@?1??q2@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int q2(int c) { R r; for (int x : r) c += x; static int b = g(2); return b + c; }

// Each one, nested too, before its init-statement and its body.
// TS-DAG: @"?$TSS2@?1??q6@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int q6(int c) { R r; for (int x : r) for (int y : r) c += x + y; static int b = g(2); return b + c; }
// TS-DAG: @"?$TSS1@?2??q9@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS2@?5??q9@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS3@?1??q9@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int q9(int c) { R r; for (static int s = g(1); int x : r) { static int k = g(5); c += x + s + k; } static int b = g(2); return b + c; }

// MSVC initializes these at run time: a std::initializer_list object and a
// temporary bound to a reference; a constexpr one stays constant.
// CHECK-DAG: @"?il@?1??i1@@YAHH@Z@4V?$initializer_list@H@std@@A" = linkonce_odr dso_local global %"class.std::initializer_list" zeroinitializer
// TS-DAG: @"?$TSS0@?1??i1@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1??i1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int i1(int c) { static std::initializer_list<int> il = {1, 2}; static int b = g(2); return (int)il.size() + b + c; }
// TS-DAG: @"?$TSS0@?1??i2@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1??i2@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int i2(int c) { static const int &r = 5; static int b = g(2); return r + b + c; }
// TS-DAG: @"?$TSS0@?1??i3@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1??i3@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int i3(int c) { static RA a = {5}; static int b = g(2); return a.r + b + c; }
// TS-DAG: @"?$TSS0@?1??i4@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int i4(int c) { constexpr static std::initializer_list<int> il = {1, 2}; static int b = g(2); return (int)il.size() + b + c; }

// A static that is never emitted still takes its slot.
// TS-DAG: @"?$TSS1@?1??u1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int u1(int c) { if (0) { static int a = g(1); c += a; } static int b = g(2); return b + c; }

// Statics in a handler.
// TS-DAG: @"?$TSS0@?3??h1@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS2@?3??h1@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS3@?1??h1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int h1(int c) { try { c = g(0); } catch (int e) { static int h = g(1); R r; for (int x : r) c += x; static int h2 = g(3); c += h + h2 + e; } static int b = g(2); return b + c; }

// Holding variables of a static structured binding: the scope number of the
// declaration and a slot each, after the declaration.
struct T2 { int a, b; template <int I> int &get() const; };
template <> struct std::tuple_size<T2> { static constexpr int value = 2; };
template <unsigned long long I> struct std::tuple_element<I, T2> { using type = int; };
T2 mkt2();
// CHECK-DAG: @"?x@?1??sb1@@YAHH@Z@4A{{.*}}" = linkonce_odr
// CHECK-DAG: @"?y@?1??sb1@@YAHH@Z@4A{{.*}}" = linkonce_odr
// TS-DAG: @"?$TSS3@?1??sb1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int sb1(int c) { static auto [x, y] = mkt2(); static int b = g(2); return x + y + b + c; }

// Templates number their instantiated bodies: the constant-ness of the
// initializer and the branch an 'if constexpr' keeps.
template <int N> struct V { static constexpr int value = N; };
struct DynV { static int value; };
template <class T> int t1(int c) { static int a = T::value; static int b = g(2); return a + b + c; }
// TS-DAG: @"?$TSS0@?1???$t1@U?$V@$00@@@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1???$t1@UDynV@@@@YAHH@Z@4HA" = linkonce_odr global i32 0
template <int N> int t5(int c) { if constexpr (N) { static int a = g(1); c += a; } static int b = g(2); return b + c; }
// TS-DAG: @"?$TSS0@?1???$t5@$0A@@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1???$t5@$00@@YAHH@Z@4HA" = linkonce_odr global i32 0
template <int N> int t3(int c) { R r; if constexpr (N) { for (int x : r) c += x; } static int b = g(2); return b + c; }
// TS-DAG: @"?$TSS0@?1???$t3@$0A@@@YAHH@Z@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS1@?1???$t3@$00@@YAHH@Z@4HA" = linkonce_odr global i32 0
template <class T> struct TC { int m(int c) { if constexpr (sizeof(T) > 1) { static int a = g(1); c += a; } static int b = g(2); return b + c; } };
// TS-DAG: @"?$TSS0@?1??m@?$TC@D@@{{.*}}@4HA" = linkonce_odr global i32 0
// In a non-template, the discarded branch counts.
// TS-DAG: @"?$TSS1@?1??n1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int n1(int c) { R r; if constexpr (false) { for (int x : r) c += x; } static int b = g(2); return b + c; }

// A lambda numbers its own statics; a range-for in it counts there.
// TS-DAG: @"?$TSS1@?1???R<lambda_1>@{{.*}}l1@@{{.*}}@4HA" = linkonce_odr global i32 0
// TS-DAG: @"?$TSS0@?1??l1@@YAHH@Z@4HA" = linkonce_odr global i32 0
inline int l1(int c) { auto l = [](int q) { R r; for (int x : r) q += x; static int la = g(1); return la + q; }; static int b = g(2); return l(c) + b; }

// thread_local statics count on their own; a constant one takes no bit.
inline int tl1(int c) { R r; for (int x : r) c += x; thread_local int t0 = 1; thread_local int t = g(1); return t0 + t + c; }

// Bit 31 of the guard word (more than 31 guarded statics, /Zc:threadSafeInit-):
// the reset mask on the exception path is a 32-bit constant.
#define S1(n) { static int v##n = g(n); c += v##n; }
#define S8(n) S1(n##0) S1(n##1) S1(n##2) S1(n##3) S1(n##4) S1(n##5) S1(n##6) S1(n##7)
inline int b32(int c) { S8(1) S8(2) S8(3) S8(4) return c; }

int use(int c) {
  return k1(c) + k2(c) + q2(c) + q6(c) + q9(c) + i1(c) + i2(c) + i3(c) + i4(c) + u1(c) + h1(c) + sb1(c) + t1<V<1>>(c) + t1<DynV>(c) +
         t5<0>(c) + t5<1>(c) + t3<0>(c) + t3<1>(c) + TC<char>().m(c) + n1(c) + l1(c) + tl1(c) + b32(c);
}

// Function bodies (after the globals above).
// NTS-LABEL: define linkonce_odr dso_local {{.*}} @"?k1@@YAHH@Z"(
// NTS: and i32 %{{.*}}, 1
// NTS-NOT: and i32
// NTS: ret i32
// NTS-LABEL: define linkonce_odr dso_local {{.*}} @"?q2@@YAHH@Z"(
// NTS: and i32 %{{.*}}, 1
// NTS: ret i32
// CHECK-LABEL: define linkonce_odr dso_local {{.*}} @"?tl1@@YAHH@Z"(
// CHECK: load i32, ptr @"??__J?1??tl1@@YAHH@Z@51"
// CHECK-NEXT: and i32 %{{.*}}, 1
// CHECK: ret i32
// NTS-LABEL: define linkonce_odr dso_local {{.*}} @"?b32@@YAHH@Z"(
// NTS: or i32 %{{.*}}, -2147483648
// NTS: and i32 %{{.*}}, 2147483647
