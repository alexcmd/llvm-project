// __declspec(guard(ignore)), as cl 19.51: the function gets no Control Flow
// Guard checks at all, also not for code inlined into it, and is never inlined.
// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -cfguard -O2 -emit-llvm -o - %s | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -cfguard -O0 -emit-llvm -o - %s | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -cfguard -O2 -S -o - %s | FileCheck %s --check-prefix=ASM

typedef void (*Fn)(void);

static __forceinline void plain(Fn f) { f(); }

// The call inlined from plain() has no check either.
// IR: define dso_local void @ignore(ptr {{.*}}) {{.*}}[[IGNORE:#[0-9]+]]
// ASM-LABEL: ignore:
// ASM-NOT: __guard_
// ASM: -- End function
__declspec(guard(ignore)) void ignore(Fn f) {
  f();
  plain(f);
}

// guard(nocf) is about the calls written in the function only.
// ASM-LABEL: nocf:
// ASM: __guard_dispatch_icall_fptr
// ASM: -- End function
__declspec(guard(nocf)) void nocf(Fn f) {
  f();
  plain(f);
}

// Not inlined, whatever the function says; the attribute may be on any
// declaration, and guard(nocf) does not replace it.
__declspec(guard(ignore)) static __forceinline void forced(Fn f);
static void forced(Fn f) { f(); }
__declspec(guard(ignore)) static void both(Fn f);
__declspec(guard(nocf)) static void both(Fn f) { f(); }
// IR-LABEL: define dso_local void @caller(
// IR: call {{.*}}void @forced(
// IR: call {{.*}}void @both(
// O0-LABEL: define dso_local void @caller(
// O0: call {{.*}}void @forced(
// O0: call {{.*}}void @both(
void caller(Fn f) {
  forced(f);
  both(f);
}

// IR: attributes [[IGNORE]] = { {{.*}}noinline{{.*}} "guard_ignore"
// O0: attributes #{{[0-9]+}} = { {{.*}}noinline{{.*}} "guard_ignore"
