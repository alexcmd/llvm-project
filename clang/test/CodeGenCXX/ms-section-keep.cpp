// MS-SECTION-KEEP: cl keeps a file-scope variable of internal linkage placed
// in a section by __declspec(allocate) or #pragma data_seg when it is not const
// and has an initializer, referenced or not (observed, cl 19.51, /Od and /O2:
// llvm-objdump -t of its objects). Such variables are tables read by walking
// the section, e.g. initializer pointers in .CRT$XCU; dropping them meant the
// initializer never ran. Const ones and ones without an initializer are
// dropped as cl drops them.
// MS-LOCAL-STATIC (F223): a function-local static is kept when emitted code
// references it (at /Od also code not generated, as if (0)) or it has a dynamic
// initializer, and dropped otherwise, in a section or not (observed, cl 19.51
// /Od and /O2; probe D:\tmp\ort\f223). A kept one in a section stays
// through the optimizer. clang -O0 used to emit all of them, so an
// unreferenced .CRT$XCU pointer ran its initializer under clang only.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -disable-llvm-passes -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck --check-prefix=DROP %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck --check-prefix=OPT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -emit-llvm -o - %s | FileCheck --check-prefix=NOCOMPAT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck --check-prefix=OPTDROP %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck --check-prefix=USED %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -debug-info-kind=limited -gcodeview -o /dev/null %s

static void f() {}
static int h() { return 3; }
struct C { C() : x(1) {} int x; };
struct C2 { constexpr C2() : x(4) {} int x; };

#pragma section(".mys$a", read, write)
#pragma section(".CRT$XCU", read)
#pragma section(".myr", read)

// Kept.
__declspec(allocate(".CRT$XCU")) static void (*crt_init)() = f;
__declspec(allocate(".mys$a")) static int custom = 6;
__declspec(allocate(".mys$a")) static int zero_init = 0;
__declspec(allocate(".mys$a")) static int arr[2] = {1, 2};
namespace { __declspec(allocate(".mys$a")) int anon = 9; }
__declspec(allocate(".mys$a")) static int dyn = h();
__declspec(allocate(".mys$a")) static C cls;
#pragma data_seg(".myd")
static int dataseg = 7;
#pragma data_seg()
__declspec(allocate(".mys$a")) static int referenced = 11;
int use() { return referenced; }

// Dropped, as cl drops them.
static int plain = 5;
__declspec(allocate(".CRT$XCU")) static void (*const crt_const)() = f;
__declspec(allocate(".myr")) static const int const_ro = 8;
__declspec(allocate(".mys$a")) static int no_init;
#pragma bss_seg(".myb")
static int bssseg;
#pragma bss_seg()
int use2() { __declspec(allocate(".mys$a")) static int local_unused = 3; return 0; }

// Local statics kept.
int loc_dyn() { __declspec(allocate(".mys$a")) static int ld_dyn = h(); return 0; }
int loc_ref() { __declspec(allocate(".mys$a")) static int ld_ref = 12; return ld_ref; }
int loc_dead() { __declspec(allocate(".mys$a")) static int ld_dead = 13; if (0) ld_dead = 1; return 0; }
int loc_nosect_ref() { static int ld_nosect_ref = 19; return ld_nosect_ref; }
// Local statics dropped.
int loc_drop() {
  __declspec(allocate(".CRT$XCU")) static void (*ld_xcu)() = f;
  __declspec(allocate(".mys$a")) static int ld_sec = 14;
  static int ld_plain = 15;
  static const int ld_const = 16;
  static int ld_target = 17;
  __declspec(allocate(".mys$a")) static int *ld_ptr = &ld_target;
  __declspec(allocate(".mys$a")) static int ld_sizeof = 18;
  static constexpr C2 ld_constexpr_ctor;
  auto unused_lambda = [] { return ld_plain; };
  (void)unused_lambda;
  return (int)sizeof(ld_sizeof);
}

// CHECK-DAG: @crt_init = internal {{global|constant}} ptr @"?f@@YAXXZ", section ".CRT$XCU"
// CHECK-DAG: @custom = internal global i32 6, section ".mys$a"
// CHECK-DAG: @zero_init = internal global i32 0, section ".mys$a"
// CHECK-DAG: @arr = internal global [2 x i32] [i32 1, i32 2], section ".mys$a"
// CHECK-DAG: @"?anon@?A0x{{[^"]+}}@@3HA" = internal global i32 9, section ".mys$a"
// CHECK-DAG: @dyn = internal global i32 0, section ".mys$a"
// CHECK-DAG: @cls = internal global %struct.C zeroinitializer, section ".mys$a"
// CHECK-DAG: @dataseg = internal global i32 7, section ".myd"
// CHECK-DAG: @llvm.compiler.used = appending global {{.*}}ptr @crt_init
// DROP-NOT: plain
// DROP-NOT: crt_const
// DROP-NOT: const_ro
// DROP-NOT: no_init
// DROP-NOT: bssseg
// Unreferenced local statics: dropped at -O0 as at -O2, as cl /Od and /O2.
// ld_dead (referenced only in if (0)): kept at -O0 (USED), dropped at -O2.
// CHECK-DAG: @"?ld_dyn@{{[^"]+}}" = internal global i32 0, section ".mys$a"
// CHECK-DAG: @"?ld_ref@{{[^"]+}}" = internal global i32 12, section ".mys$a"
// CHECK-DAG: @"?ld_nosect_ref@{{[^"]+}}" = internal global i32 19
// DROP-NOT: local_unused
// DROP-NOT: ld_xcu
// DROP-NOT: ld_sec
// DROP-NOT: ld_plain@
// DROP-NOT: ld_const
// DROP-NOT: ld_target
// DROP-NOT: ld_ptr
// DROP-NOT: ld_sizeof
// DROP-NOT: ld_constexpr
// OPTDROP-NOT: local_unused
// OPTDROP-NOT: ld_dead
// USED: @llvm.compiler.used = appending global {{.*}}ptr @crt_init{{.*}}ptr @"?ld_dyn@{{[^"]+}}", ptr @"?ld_ref@{{[^"]+}}", ptr @"?ld_dead@{{[^"]+}}"]

// After the optimizer: still there, and the referenced one is still loaded.
// OPT-DAG: @crt_init = internal {{global|constant}} ptr @"?f@@YAXXZ", section ".CRT$XCU"
// OPT-DAG: @custom = internal global i32 6, section ".mys$a"
// OPT-DAG: @zero_init = internal global i32 0, section ".mys$a"
// OPT-DAG: @dataseg = internal global i32 7, section ".myd"
// OPT-DAG: @cls = internal global {{.*}} section ".mys$a"
// OPT-DAG: load i32, ptr @referenced
// A referenced local static in a section stays, and so does its load (cl /O2).
// OPT-DAG: @"?ld_ref@{{[^"]+}}" = internal global i32 12, section ".mys$a"
// OPT-DAG: load i32, ptr @"?ld_ref@
// OPT-DAG: @"?ld_dyn@{{[^"]+}}" = internal global i32 0, section ".mys$a"

// Without -fms-compatibility (not cl's mode): unchanged.
// NOCOMPAT-NOT: crt_init
// NOCOMPAT-NOT: llvm.compiler.used
