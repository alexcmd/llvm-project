// MS-SECTION-KEEP in C: cl keeps an unreferenced static initializer pointer
// placed in .CRT$XCU by __declspec(allocate) (observed, cl 19.51 /O2: the
// initializer runs), drops a const one. See CodeGenCXX/ms-section-keep.cpp.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -emit-llvm -O2 -o - %s | FileCheck %s

static int hit;
static void reg(void) { hit = 1; }
#pragma section(".CRT$XCU", read)
__declspec(allocate(".CRT$XCU")) static void (*p_reg)(void) = reg;
__declspec(allocate(".CRT$XCU")) static void (*const p_const)(void) = reg;
int get(void) { return hit; }

// CHECK: @p_reg = internal {{global|constant}} ptr @reg, section ".CRT$XCU"
// CHECK-NOT: @p_const
// CHECK: @llvm.compiler.used = appending global {{.*}}ptr @p_reg
// The initializer stays and still stores (GlobalOpt narrows the flag to i1).
// CHECK: store i1 true, ptr @hit
