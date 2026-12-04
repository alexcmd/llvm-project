// CL-ATEXIT-STUB-LINKAGE: the `dynamic atexit destructor` (??__F) of a static
// local is External in a pick-any COMDAT in cl 19.44 when the enclosing
// function is inline (explicitly or implicitly), Static otherwise (observed
// with dumpbin /symbols, x64, /Od and /O2). Names are cl's.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -emit-llvm %s -o - | FileCheck %s --check-prefix=NEG
// Other ABIs keep the internal stub.
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -fno-use-cxa-atexit -emit-llvm %s -o - | FileCheck %s --check-prefix=ITANIUM

struct S { S(); ~S(); int v; };

// External (linkonce_odr, own COMDAT).
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fs@?1??get@@YAAEAHXZ@YAXXZ"() {{.*}}comdat
inline int &get() { static S s; return s.v; }
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fa1@?1??m@A@@QEAAHXZ@YAXXZ"() {{.*}}comdat
struct A { int m() { static S a1; return a1.v; } };
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fb1@?1??m@?$B@H@@QEAAHXZ@YAXXZ"() {{.*}}comdat
template <class T> struct B { int m() { static S b1; return b1.v; } };
// An out-of-class explicit specialization of a member defined in the class.
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fi1@?1??m@?$B@D@@QEAAHXZ@YAXXZ"() {{.*}}comdat
template <> int B<char>::m() { static S i1; return i1.v; }
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fk2@?1???$t2@H@@YAHXZ@YAXXZ"() {{.*}}comdat
template <class T> inline int t2() { static S k2; return k2.v; }
// CHECK-DAG: define linkonce_odr dso_local void @"??__Ff1@?4??nest@@YAHH@Z@YAXXZ"() {{.*}}comdat
inline int nest(int x) { if (x) { static S f1; return f1.v; } return 0; }
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fd1@?1??tl@@YAHXZ@YAXXZ"() {{.*}}comdat
inline int tl() { thread_local S d1; return d1.v; }
// CHECK-DAG: define linkonce_odr dso_local void @"??__Fc1@?1???R<lambda_1>@?1??lam@@YAHXZ@{{.*}}"() {{.*}}comdat
inline int lam() { auto l = [] { static S c1; return c1.v; }; return l(); }

// Static (internal).
// NEG-DAG: define internal void @"??__Fg1@?1??ni@@YAHXZ@YAXXZ"()
int ni() { static S g1; return g1.v; }
// NEG-DAG: define internal void @"??__Fk1@?1???$t1@H@@YAHXZ@YAXXZ"()
template <class T> int t1() { static S k1; return k1.v; }
// NEG-DAG: define internal void @"??__Fk4@?1???$t1@D@@YAHXZ@YAXXZ"()
template <> int t1<char>() { static S k4; return k4.v; }
// NEG-DAG: define internal void @"??__Fu@?1??sget@@YAAEAHXZ@YAXXZ"()
static int &sget() { static S u; return u.v; }
// Not externally visible: kept internal (cl: External under its per-TU
// anonymous namespace name).
// NEG-DAG: define internal void @"??__Fe1@?1??an@?A0x{{[0-9A-F]+}}@@YAHXZ@YAXXZ"()
namespace { inline int an() { static S e1; return e1.v; } }
// Not a static local (cl: Static).
// NEG-DAG: define internal void @"??__Fgi@@YAXXZ"()
inline S gi;

// ITANIUM-NOT: define linkonce_odr {{.*}}void @__dtor_

int use() {
  A a;
  B<int> b;
  B<char> bc;
  return get() + a.m() + b.m() + bc.m() + t2<int>() + nest(1) + tl() + lam() +
         ni() + t1<int>() + t1<char>() + sget() + an() + gi.v;
}
