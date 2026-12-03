// CL-EH-NO-UNWIND: clang-cl without /EH: C++ handlers run, nothing is cleaned
// up when an exception unwinds, no function is taken as one that does not
// throw (noexcept or not), and catch (...) also takes structured exceptions
// (bit 0 of EHFlags and bit 5 of the FuncInfo4 header clear).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -O2 -emit-llvm -o - %s | FileCheck --check-prefix=OPT %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -S -o - %s | FileCheck --check-prefix=FH3 %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fcxx-exceptions -fexceptions -S -o - %s | FileCheck --check-prefix=EHS %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -emit-llvm -o - %s -DSEH | FileCheck --check-prefix=SEH %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -O2 -emit-llvm -o - %s -DINL | FileCheck --check-prefix=INL %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-eh-no-unwind -O2 -emit-llvm -o - %s -DINL | FileCheck --check-prefix=INL %s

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

// A function with __try: the destructor of an object does not run when a C++
// or structured exception unwinds either (cl 19.44, observed); __finally does.
// SEH-LABEL: define dso_local void @"?sd@@YAXXZ"()
// SEH-SAME: personality ptr @__C_specific_handler
// SEH: invoke void @"?h@@YAXXZ"()
// SEH: call void @"?fin$0@0@sd@@"(i8 noundef 0,
// SEH-NEXT: call void @"??1D@@QEAA@XZ"
// SEH-NEXT: ret void
// SEH: cleanuppad within none []
// SEH-NOT: "??1D@@QEAA@XZ"
// SEH: call void @"?fin$0@0@sd@@"(i8 noundef 1,
// SEH-NEXT: cleanupret from {{.*}} unwind to caller
void sd() {
  D d;
  __try {
    h();
  } __finally {
    t();
  }
}
#endif

#ifdef INL
// The handler of an inlined function (or lambda) belongs to the caller then;
// its catch (...) still takes structured exceptions: the inliner gives the
// caller "ms-eh-no-unwind" too.
__declspec(noinline) int bad(int k);
inline int guard(int k) {
  try { return bad(k); } catch (...) { return -1; }
}
// INL-LABEL: define dso_local noundef i32 @"?viaGuard@@YAHH@Z"(
// INL-SAME: #[[G:[0-9]+]]
// INL: catchpad within {{.*}} [ptr null, i32 0, ptr null]
int viaGuard(int k) { return guard(k); }
// INL-LABEL: define dso_local noundef i32 @"?viaLambda@@YAHH@Z"(
// INL-SAME: #[[G]]
// INL: catchpad within {{.*}} [ptr null, i32 0, ptr null]
int viaLambda(int k) {
  return [&] { try { return bad(k); } catch (...) { return -2; } }();
}
// INL: attributes #[[G]] = { {{.*}}"ms-eh-no-unwind"
#endif
