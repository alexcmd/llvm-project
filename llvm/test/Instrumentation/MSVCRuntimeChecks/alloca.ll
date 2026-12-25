; CL-RTC: an _alloca under /RTCs gets 36 bytes more and goes to a list, whose
; head is a variable of the frame; the list is empty before the first _alloca.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

; CHECK-DAG: @"f$rtcName$0" = internal constant [14 x i8] c"__$AllocaPad$\00", align 1
; CHECK-DAG: @"f$rtcVarDesc" = internal constant [2 x { i32, i32, ptr }] [{ i32, i32, ptr } { i32 24, i32 8, ptr @"f$rtcName$0" }, { i32, i32, ptr } { i32 4, i32 10, ptr @"f$rtcName$1" }]

declare void @g(ptr)

define void @f(i64 %n) "msvc-rtc"="s" {
; CHECK-LABEL: define void @f(
; CHECK:         call void @llvm.memset.inline.p0.i64(ptr align 16 %rtc.frame, i8 -52, i64 40, i1 false)
; CHECK-NEXT:    [[HEAD:%.*]] = getelementptr inbounds i8, ptr %rtc.frame, i64 24
; CHECK-NEXT:    store ptr null, ptr [[HEAD]]
; CHECK-NEXT:    [[SIZE:%.*]] = add i64 %n, 36
; CHECK-NEXT:    [[BLOCK:%.*]] = alloca i8, i64 [[SIZE]], align 16
; CHECK-NEXT:    [[HEAD1:%.*]] = getelementptr inbounds i8, ptr %rtc.frame, i64 24
; CHECK-NEXT:    call void @_RTC_AllocaHelper(ptr [[BLOCK]], i64 [[SIZE]], ptr [[HEAD1]])
; CHECK-NEXT:    %p = getelementptr inbounds i8, ptr [[BLOCK]], i64 32
; CHECK-NEXT:    call void @g(ptr %p)
; CHECK-NEXT:    [[HEAD2:%.*]] = getelementptr inbounds i8, ptr %rtc.frame, i64 24
; CHECK-NEXT:    [[LIST:%.*]] = load ptr, ptr [[HEAD2]]
; CHECK-NEXT:    call void @_RTC_CheckStackVars2(ptr %rtc.frame, ptr @"f$rtcFrameData", ptr [[LIST]])
; CHECK-NEXT:    ret void
  %a = alloca [10 x i8], align 1, !msvc.rtc.var !0
  %p = alloca i8, i64 %n, align 16, !msvc.rtc.alloca !1
  call void @g(ptr %p)
  ret void
}

; A constant size in the entry block.
define void @const() "msvc-rtc"="s" {
; CHECK-LABEL: define void @const(
; CHECK:         store ptr null, ptr
; CHECK:         [[BLOCK:%.*]] = alloca i8, i64 52, align 16
; CHECK:         call void @_RTC_AllocaHelper(ptr [[BLOCK]], i64 52, ptr
; CHECK:         call void @_RTC_CheckStackVars2(
  %p = alloca i8, i64 16, align 16, !msvc.rtc.alloca !1
  call void @g(ptr %p)
  ret void
}

!0 = !{!"a", i32 1, null}
!1 = !{}
