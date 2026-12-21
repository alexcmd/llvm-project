// MS-SECTION-KEEP in C: cl keeps an unreferenced static with an initializer
// that is placed in a section by __declspec(allocate) or is const, in a
// section or not (observed, cl 19.51 /Od and /O2, F223; probe D:\tmp\ort\f223):
// an initializer pointer in .CRT$XCU runs, const or not. See
// CodeGenCXX/ms-section-keep.cpp.
// MS-LOCAL-STATIC in C: a function-local static is kept the same way, and
// when it is referenced (odr-used); others are dropped at -O0 as at -O2.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck --check-prefix=O2NOT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck --check-prefix=O0 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -o - %s | FileCheck --check-prefix=O0NOT %s

static int hit;
static void reg(void) { hit = 1; }
#pragma section(".CRT$XCU", read)
#pragma section(".mys", read, write)
__declspec(allocate(".CRT$XCU")) static void (*p_reg)(void) = reg;
__declspec(allocate(".CRT$XCU")) static void (*const p_const)(void) = reg;
static const int g_const = 3;
static int g_plain = 4;
int get(void) { return hit; }

int loc(void) {
  __declspec(allocate(".CRT$XCU")) static void (*l_xcu)(void) = reg;
  __declspec(allocate(".mys")) static int l_sec = 5;
  static const int l_const = 6;
  static int l_target = 7;
  static int *l_ptr = &l_target;
  static int l_plain = 8;
  __declspec(allocate(".mys")) static int l_noinit;
  static int l_sizeof = 9;
  static int l_dead = 10;
  if (0) l_dead = 1;
  return (int)sizeof(l_sizeof);
}

// CHECK-DAG: @p_reg = internal {{global|constant}} ptr @reg, section ".CRT$XCU"
// CHECK-DAG: @p_const = internal constant ptr @reg, section ".CRT$XCU"
// CHECK-DAG: @g_const = internal constant i32 3
// CHECK-DAG: @loc.l_xcu = internal {{global|constant}} ptr @reg, section ".CRT$XCU"
// CHECK-DAG: @loc.l_sec = internal global i32 5, section ".mys"
// CHECK-DAG: @loc.l_const = internal constant i32 6
// CHECK-DAG: @llvm.compiler.used = appending global {{.*}}ptr @p_reg
// O2NOT-NOT: g_plain
// O2NOT-NOT: l_ptr
// O2NOT-NOT: l_plain
// O2NOT-NOT: l_noinit
// O2NOT-NOT: l_sizeof
// O2NOT-NOT: l_dead
// The initializer stays and still stores (GlobalOpt narrows the flag to i1).
// CHECK: store i1 true, ptr @hit

// O0-DAG: @loc.l_target = internal global i32 7
// O0-DAG: @loc.l_dead = internal global i32 10
// O0-DAG: @loc.l_xcu = internal global ptr @reg, section ".CRT$XCU"
// O0NOT-NOT: l_ptr
// O0NOT-NOT: l_plain
// O0NOT-NOT: l_noinit
// O0NOT-NOT: l_sizeof
