// openrt F153: a throwing destructor inlined into the EH cleanup of a try
// block leaves the cleanup ending in a noreturn call. Its cleanupret, and the
// catchswitch it unwinds to, must survive /O2: otherwise the throw of 1 finds
// no handler and terminates without running ~DT. cl: catch (int) is found,
// unwinding runs ~DT, its throw terminates (__processing_throw 1).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fcxx-exceptions -fexceptions -fms-extensions -O2 -emit-llvm -o - %s | FileCheck %s

__declspec(noinline) void th(int v) { throw v; }
struct DT { ~DT() noexcept(false) { throw 2; } };
int f() {
  try { DT d; th(1); } catch (int) {}
  return 5;
}

// CHECK-LABEL: define {{.*}} @"?f@@YAHXZ"()
// CHECK: invoke void @"?th@@YAXH@Z"(i32 noundef 1)
// CHECK-NEXT: to label %{{.*}} unwind label %[[CLEANUP:.*]]
// CHECK: [[CLEANUP]]:
// CHECK-NEXT: [[CP:%.*]] = cleanuppad within none []
// CHECK: call void @_CxxThrowException({{.*}}) #{{[0-9]+}} [ "funclet"(token [[CP]]) ]
// CHECK: cleanupret from [[CP]] unwind label %[[DISPATCH:.*]]
// CHECK: [[DISPATCH]]:
// CHECK-NEXT: catchswitch within none [label %[[CATCH:.*]]] unwind to caller
// CHECK: [[CATCH]]:
// CHECK-NEXT: catchpad within {{.*}} [ptr @"??_R0H@8", i32 0, ptr null]
