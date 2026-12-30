// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -stack-protector 2 -fms-seh-async-try -emit-llvm -o - %s | FileCheck %s --check-prefixes=EH4,ASYNC
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-seh-async-try -emit-llvm -o - %s | FileCheck %s --check-prefix=EH3
// RUN: %clang_cc1 -triple i686-pc-windows-gnu -fms-extensions -stack-protector 2 -fms-seh-async-try -emit-llvm -o - %s | FileCheck %s --check-prefix=EH3
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -stack-protector 2 -emit-llvm -o - %s | FileCheck %s --check-prefix=NOASYNC

// openrt I-51 G2: cl x86 registers _except_handler4 under /GS (the clang-cl
// default, -stack-protector 2) and _except_handler3 under /GS-.
// I-51 G1: with -fms-seh-async-try (clang-cl default on x86 too) the __try
// around a lone load is kept: the load is volatile after llvm.seh.try.begin.
// The body leaves through return, so no llvm.seh.try.end is reached on the normal path (as on x86-64).
// cl x86 (14.51, dumpbin /symbols): the lone load of seh.c references
// __except_handler4 under /GS and __except_handler3 under /GS-, so the
// personality is asserted with the clang-cl default of G1; without it the __try
// has nothing a synchronous clang can catch and seh_load gets no personality (fourth run).

int seh_load(int *p) {
  __try {
    return *p;
  } __except (1) {
    return -1;
  }
}

// EH4-LABEL: define dso_local {{.*}}@seh_load(
// EH4-SAME: personality ptr @_except_handler4
// EH3-LABEL: define dso_local {{.*}}@seh_load(
// EH3-SAME: personality ptr @_except_handler3
// ASYNC: invoke void @llvm.seh.try.begin()
// ASYNC: load volatile i32, ptr
// NOASYNC-LABEL: define dso_local {{.*}}@seh_load(
// NOASYNC-NOT: personality
