// CL-EH-NO-UNWIND: clang-cl without /EH: C++ handlers run, nothing is cleaned
// up when an exception unwinds, no function is taken as one that does not
// throw (noexcept or not), and catch (...) also takes structured exceptions
// (bit 0 of EHFlags and bit 5 of the FuncInfo4 header clear).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -O2 -emit-llvm -o - %s | FileCheck --check-prefix=OPT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -S -o - %s | FileCheck --check-prefix=FH3 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -S -o - %s | FileCheck --check-prefix=EHS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -emit-llvm -o - %s -DSEH | FileCheck --check-prefix=SEH %s

struct D { D(); ~D(); };
void h() noexcept;
__declspec(nothrow) void n();
void g(D);

// CHECK-LABEL: define dso_local noundef i32 @"?f@@YAHXZ"()
// CHECK-SAME: #[[F:[0-9]+]] personality ptr @__CxxFrameHandler3
// CHECK: invoke noundef ptr @"??0D@@QEAA@XZ"
// CHECK: invoke void @"?h@@YAXXZ"()
// CHECK: invoke void @"?n@@YAXXZ"()
// CHECK: catchswitch within none [label %{{.*}}] unwind to caller
// CHECK-NOT: cleanuppad
// CHECK: catchpad within {{.*}} [ptr @"??_R0H@8"
// CHECK: catchpad within {{.*}} [ptr null, i32 0, ptr null]
// OPT-LABEL: define dso_local noundef{{.*}} i32 @"?f@@YAHXZ"()
// OPT: invoke void @"?h@@YAXXZ"()
// OPT-NOT: cleanuppad
// FH3-LABEL: "$cppxdata$?f@@YAHXZ":
// FH3: .long 0 # EHFlags
// EHS-LABEL: "$cppxdata$?f@@YAHXZ":
// EHS: .long 1 # EHFlags
int f() {
  D d;
  try {
    D e;
    h();
    n();
    g(D());
  } catch (int) {
    return 1;
  } catch (...) {
    return 2;
  }
  return 0;
}

// No nounwind on a function that throws, none without handlers is invoked.
// CHECK-LABEL: define dso_local void @"?t@@YAXXZ"()
// CHECK-SAME: #[[T:[0-9]+]] {
// CHECK: call noundef ptr @"??0D@@QEAA@XZ"
// CHECK: call void @_CxxThrowException
void t() {
  D d;
  throw 1;
}

// CHECK-LABEL: define dso_local noundef ptr @"?nw@@YAPEAUD@@XZ"()
// CHECK-NOT: invoke
// CHECK: ret ptr
D *nw() { return new D; }

// CHECK: attributes #[[F]] = { {{.*}}"ms-eh-no-unwind"
// CHECK-NOT: attributes #[[T]] = {{.*}}nounwind{{[ "]}}

#ifdef SEH
// __try and __finally are as before.
// SEH-LABEL: define dso_local void @"?s@@YAXXZ"()
// SEH-SAME: personality ptr @__C_specific_handler
// SEH: invoke void @"?h@@YAXXZ"
// SEH: cleanuppad
void s() {
  __try {
    h();
  } __finally {
    t();
  }
}
#endif
