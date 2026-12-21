// MS-SECTION-KEEP: cl keeps a file-scope variable of internal linkage placed
// in a section by __declspec(allocate) or #pragma data_seg when it is not const
// and has an initializer, referenced or not (observed, cl 19.51, /Od and /O2:
// llvm-objdump -t of its objects). Such variables are tables read by walking
// the section, e.g. initializer pointers in .CRT$XCU; dropping them meant the
// initializer never ran. Const ones, ones without an initializer and local
// statics are dropped as cl drops them.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -disable-llvm-passes -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck --check-prefix=DROP %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck --check-prefix=OPT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -emit-llvm -o - %s | FileCheck --check-prefix=NOCOMPAT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck --check-prefix=OPTDROP %s

static void f() {}
static int h() { return 3; }
struct C { C() : x(1) {} int x; };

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
// The unreferenced local static is not a root: the optimizer drops it, as cl
// /O2 does. cl /Od drops it too (observed, cl 19.51); at -O0 it is still
// emitted (not done here; open row of r7-int, D:\tmp\ort\r7-int\report.md).
// OPTDROP-NOT: local_unused

// After the optimizer: still there, and the referenced one is still loaded.
// OPT-DAG: @crt_init = internal {{global|constant}} ptr @"?f@@YAXXZ", section ".CRT$XCU"
// OPT-DAG: @custom = internal global i32 6, section ".mys$a"
// OPT-DAG: @zero_init = internal global i32 0, section ".mys$a"
// OPT-DAG: @dataseg = internal global i32 7, section ".myd"
// OPT-DAG: @cls = internal global {{.*}} section ".mys$a"
// OPT-DAG: load i32, ptr @referenced

// Without -fms-compatibility (not cl's mode): unchanged.
// NOCOMPAT-NOT: crt_init
// NOCOMPAT-NOT: llvm.compiler.used
