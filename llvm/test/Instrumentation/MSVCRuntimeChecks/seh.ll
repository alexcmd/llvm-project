; CL-RTC: variables that an outlined __finally block uses. The frame and the
; flag escape to it.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

declare void @llvm.fake.use(...)
declare void @llvm.localescape(...)
declare ptr @llvm.localrecover(ptr, ptr, i32 immarg)
declare ptr @llvm.localaddress()
declare void @g()
declare void @h(ptr)
declare i32 @__C_specific_handler(...)

define void @f() "msvc-rtc"="su" personality ptr @__C_specific_handler {
; CHECK-LABEL: define void @f(
; CHECK:         call void (...) @llvm.localescape(ptr %rtc.frame, ptr %x, ptr %x.rtc.assigned)
; CHECK:         call void @_RTC_CheckStackVars(ptr %rtc.frame, ptr @"f$rtcFrameData")
; CHECK-NEXT:    ret void
; CHECK-NOT:     _RTC_CheckStackVars
entry:
  %buf = alloca [4 x i8], align 1, !msvc.rtc.var !0
  %x = alloca i32, align 4, !msvc.rtc.var !1
  call void (...) @llvm.localescape(ptr %buf, ptr %x)
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !2
  invoke void @g() to label %ok unwind label %pad
ok:
  store i32 1, ptr %x
  %fp = call ptr @llvm.localaddress()
  call void @fin(i8 0, ptr %fp)
  ret void
pad:
  %cp = cleanuppad within none []
  %fp1 = call ptr @llvm.localaddress()
  call void @fin(i8 1, ptr %fp1) [ "funclet"(token %cp) ]
  cleanupret from %cp unwind to caller
}

define internal void @fin(i8 %abnormal, ptr %fp) "msvc-rtc"="su" {
; CHECK-LABEL: define internal void @fin(
; CHECK-NEXT:    [[FRAME:%.*]] = call ptr @llvm.localrecover(ptr @f, ptr %fp, i32 0)
; CHECK-NEXT:    %buf = getelementptr inbounds i8, ptr [[FRAME]], i64 4
; CHECK-NEXT:    %x = call ptr @llvm.localrecover(ptr @f, ptr %fp, i32 1)
; CHECK-NEXT:    [[FLAG:%.*]] = call ptr @llvm.localrecover(ptr @f, ptr %fp, i32 2)
; CHECK-NEXT:    %loc = alloca i32, align 4
; CHECK-NEXT:    call void @llvm.memset.inline.p0.i64(ptr align 4 %loc, i8 -52, i64 4, i1 false)
; CHECK-NEXT:    %lv = load i32, ptr %loc
; CHECK-NEXT:    call void @h(ptr %buf)
; CHECK-NEXT:    load i64, ptr [[FLAG]]
; CHECK:         call void @_RTC_UninitUse(ptr @"fin$rtcName$0")
; CHECK:         load i32, ptr %x
; CHECK-NEXT:    %s = add i32 %v, %lv
; CHECK-NEXT:    ret void
  %buf = call ptr @llvm.localrecover(ptr @f, ptr %fp, i32 0)
  %x = call ptr @llvm.localrecover(ptr @f, ptr %fp, i32 1)
  ; The locals of the helper come after the calls that find the parent's frame.
  %loc = alloca i32, align 4, !msvc.rtc.var !4
  %lv = load i32, ptr %loc
  call void @h(ptr %buf)
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !3
  %v = load i32, ptr %x, !msvc.rtc.read !3
  %s = add i32 %v, %lv
  ret void
}

; A spilled indirect argument is stored in front of the entry block.
define void @spill(i32 %n, [2 x i64] %agg.coerce) "msvc-rtc"="s" {
; CHECK-LABEL: define void @spill(
; CHECK-NEXT:  entry:
; CHECK-NEXT:    %agg = alloca [2 x i64], align 8
; CHECK-NEXT:    store [2 x i64] %agg.coerce, ptr %agg
; CHECK-NEXT:    %r = alloca i32, align 4
; CHECK-NEXT:    call void @llvm.memset.inline.p0.i64(ptr align 4 %r, i8 -52, i64 4, i1 false)
; CHECK-NEXT:    store i32 %n, ptr %r
entry:
  %agg = alloca [2 x i64], align 8
  store [2 x i64] %agg.coerce, ptr %agg
  %r = alloca i32, align 4, !msvc.rtc.var !4
  store i32 %n, ptr %r
  ret void
}

!0 = !{!"buf", i32 1, null}
!1 = !{!"x", i32 2, !2}
!2 = distinct !{}
!3 = !{}
!4 = !{!"loc", i32 0, null}
