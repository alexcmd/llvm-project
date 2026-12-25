; CL-RTC: the frame of a coroutine outlives its stack frame: no check of the
; stack, but the flags of /RTCu work.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

declare void @llvm.fake.use(...)

define i32 @coro() presplitcoroutine "msvc-rtc"="su" {
; CHECK-LABEL: define i32 @coro(
; CHECK-NOT:     rtc.frame
; CHECK-NOT:     memset
; CHECK:         %a = alloca [10 x i8], align 1{{$}}
; CHECK:         call void @_RTC_UninitUse(
; CHECK-NOT:     _RTC_CheckStackVars
; CHECK:         ret i32
  %a = alloca [10 x i8], align 1, !msvc.rtc.var !0
  %x = alloca i32, align 4, !msvc.rtc.var !1
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !2
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !3
  %v = load i32, ptr %x, !msvc.rtc.read !3
  ret i32 %v
}

!0 = !{!"a", i32 1, null}
!1 = !{!"x", i32 2, !2}
!2 = distinct !{}
!3 = !{}
