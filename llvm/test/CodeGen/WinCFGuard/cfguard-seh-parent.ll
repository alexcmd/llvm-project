; RUN: split-file %s %t
; RUN: llc < %t/seh64.ll -mtriple=x86_64-pc-windows-msvc | FileCheck %s --check-prefixes=CHECK,X64
; RUN: llc < %t/seh32.ll -mtriple=i686-pc-windows-msvc | FileCheck %s --check-prefixes=CHECK,X86
; RUN: llc < %t/cxx32.ll -mtriple=i686-pc-windows-msvc | FileCheck %s --check-prefixes=CHECK,X86

; Only functions whose address escapes are in the guard function table. MSVC
; lists neither the parent function of an SEH __finally or filter function (the
; funclet recovers the parent's frame through it), nor a personality routine
; (named by the unwind data, or on 32-bit x86 stored into the fs:[0]
; registration node and checked with .sxdata), nor an __ehhandler$ thunk.

; CHECK:         .section .gfids$y
; CHECK-NOT:     .symidx
; X64:           .symidx escapes
; X86:           .symidx _escapes
; CHECK-NOT:     .symidx

;--- seh64.ll
@fp = dso_local global ptr @escapes, align 8

declare dso_local void @escapes()

define dso_local i32 @parent() personality ptr @__C_specific_handler {
entry:
  %r = alloca i32, align 4
  call void (...) @llvm.localescape(ptr %r)
  invoke void @may_throw()
          to label %cont unwind label %cleanup

cont:
  %fp1 = call ptr @llvm.localaddress()
  call void @"?fin$0@0@parent@@"(i8 0, ptr %fp1)
  ret i32 0

cleanup:
  %cp = cleanuppad within none []
  %fp2 = call ptr @llvm.localaddress()
  call void @"?fin$0@0@parent@@"(i8 1, ptr %fp2) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

define internal void @"?fin$0@0@parent@@"(i8 %abnormal, ptr %frame) noinline {
entry:
  %r = call ptr @llvm.localrecover(ptr @parent, ptr %frame, i32 0)
  store volatile i32 1, ptr %r, align 4
  ret void
}

declare ptr @llvm.localaddress()
declare void @llvm.localescape(...)
declare ptr @llvm.localrecover(ptr, ptr, i32)
declare dso_local void @may_throw()
declare dso_local i32 @__C_specific_handler(...)

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"cfguard", i32 2}

;--- seh32.ll
@fp = dso_local global ptr @escapes, align 4

declare dso_local void @escapes()

define dso_local i32 @parent() personality ptr @_except_handler3 {
entry:
  %r = alloca i32, align 4
  call void (...) @llvm.localescape(ptr %r)
  invoke void @may_throw()
          to label %cont unwind label %catch.dispatch

cont:
  ret i32 0

catch.dispatch:
  %cs = catchswitch within none [label %except] unwind to caller

except:
  %cp = catchpad within %cs [ptr @"?filt$0@0@parent@@"]
  catchret from %cp to label %cont
}

define internal i32 @"?filt$0@0@parent@@"() {
entry:
  %ebp = call ptr @llvm.frameaddress.p0(i32 1)
  %fp = call ptr @llvm.eh.recoverfp(ptr @parent, ptr %ebp)
  %r = call ptr @llvm.localrecover(ptr @parent, ptr %fp, i32 0)
  store volatile i32 1, ptr %r, align 4
  ret i32 1
}

declare ptr @llvm.frameaddress.p0(i32)
declare ptr @llvm.eh.recoverfp(ptr, ptr)
declare void @llvm.localescape(...)
declare ptr @llvm.localrecover(ptr, ptr, i32)
declare dso_local void @may_throw()
declare dso_local i32 @_except_handler3(...)

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"cfguard", i32 2}

;--- cxx32.ll
@fp = dso_local global ptr @escapes, align 4

declare dso_local void @escapes()

define dso_local i32 @parent() personality ptr @__CxxFrameHandler3 {
entry:
  invoke void @may_throw()
          to label %cont unwind label %catch.dispatch

cont:
  ret i32 0

catch.dispatch:
  %cs = catchswitch within none [label %catch] unwind to caller

catch:
  %cp = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %cp to label %cont
}

declare dso_local void @may_throw()
declare dso_local i32 @__CxxFrameHandler3(...)

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"cfguard", i32 2}
