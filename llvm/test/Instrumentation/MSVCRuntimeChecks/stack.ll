; CL-RTC: cl /RTCs. The aggregates and the variables whose address is taken go
; to one alloca between guards; the others are only filled.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

; CHECK-DAG: @"f$rtcName$0" = internal constant [2 x i8] c"x\00", align 1
; CHECK-DAG: @"f$rtcName$1" = internal constant [4 x i8] c"buf\00", align 1
; CHECK-DAG: @"f$rtcVarDesc" = internal constant [2 x { i32, i32, ptr }] [{ i32, i32, ptr } { i32 20, i32 4, ptr @"f$rtcName$0" }, { i32, i32, ptr } { i32 4, i32 10, ptr @"f$rtcName$1" }]
; CHECK-DAG: @"f$rtcFrameData" = internal constant { i32, ptr } { i32 2, ptr @"f$rtcVarDesc" }
; CHECK-DAG: @"_RTC_InitBase.rtc$IMZ" = internal constant ptr @_RTC_InitBase, section ".rtc$IMZ", comdat, align 8
; CHECK-DAG: @"_RTC_Shutdown.rtc$TMZ" = internal constant ptr @_RTC_Shutdown, section ".rtc$TMZ", comdat, align 8
; CHECK-DAG: @llvm.compiler.used = {{.*}}@"_RTC_InitBase.rtc$IMZ"{{.*}}@"_RTC_Shutdown.rtc$TMZ"
; The tables of a function that stays where it is go with it.
; CHECK-DAG: @"c$rtcFrameData" = internal constant { i32, ptr } { i32 1, ptr @"c$rtcVarDesc" }, comdat($c)

declare void @llvm.fake.use(...)
declare void @g(ptr)

define i32 @f(i64 %i) "msvc-rtc"="s" {
; CHECK-LABEL: define i32 @f(
; CHECK-NEXT:  entry:
; CHECK-NEXT:    %rtc.frame = alloca <{ i32, [10 x i8], i32, i8, i8, i32, i32, i32 }>, align 16
; CHECK-NEXT:    %plain = alloca i32, align 4
; CHECK-NEXT:    call void @llvm.memset.inline.p0.i64(ptr align 4 %plain, i8 -52, i64 4, i1 false)
; CHECK-NEXT:    call void @llvm.memset.inline.p0.i64(ptr align 16 %rtc.frame, i8 -52, i64 32, i1 false)
; CHECK-NEXT:    store i32 0, ptr %plain
; CHECK-NEXT:    [[X:%.*]] = getelementptr inbounds i8, ptr %rtc.frame, i64 20
; CHECK-NEXT:    call void @g(ptr [[X]])
; CHECK-NEXT:    [[B:%.*]] = getelementptr inbounds i8, ptr %rtc.frame, i64 4
; CHECK-NEXT:    %p = getelementptr inbounds [10 x i8], ptr [[B]], i64 0, i64 %i
; CHECK-NEXT:    store i8 1, ptr %p
; CHECK-NEXT:    %r = load i32, ptr %plain
; CHECK-NEXT:    call void @_RTC_CheckStackVars(ptr %rtc.frame, ptr @"f$rtcFrameData")
; CHECK-NEXT:    ret i32 %r
entry:
  %buf = alloca [10 x i8], align 1, !msvc.rtc.var !0
  %x = alloca i32, align 4, !msvc.rtc.var !1
  %plain = alloca i32, align 4, !msvc.rtc.var !2
  store i32 0, ptr %plain
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.addr !3
  call void @g(ptr %x)
  %p = getelementptr inbounds [10 x i8], ptr %buf, i64 0, i64 %i
  store i8 1, ptr %p
  %r = load i32, ptr %plain, !msvc.rtc.read !3
  ret i32 %r
}

; Nothing to check: the variable is filled.
define void @none() "msvc-rtc"="s" {
; CHECK-LABEL: define void @none(
; CHECK-NEXT:    %plain = alloca i32, align 4
; CHECK-NEXT:    call void @llvm.memset.inline.p0.i64(ptr align 4 %plain, i8 -52, i64 4, i1 false)
; CHECK-NEXT:    store i32 0, ptr %plain
; CHECK-NEXT:    ret void
  %plain = alloca i32, align 4, !msvc.rtc.var !2
  store i32 0, ptr %plain
  ret void
}

; A large frame is filled by one inline rep stosb: no call of memset. rax holds
; eight bytes of 0xCC (i64 -3689348814741910324). rax, rcx and rdi are outputs
; as well, so that nothing lives in them across the fill once it is inlined.
define void @large() "msvc-rtc"="s" {
; CHECK-LABEL: define void @large(
; CHECK:         call { i64, i64, i64 } asm sideeffect "rep stosb", "={rax},={rcx},={rdi},{rax},{rcx},{rdi},~{memory},~{dirflag},~{fpsr},~{flags}"(i64 -3689348814741910324, i64 1024, ptr %rtc.frame)
; CHECK:         call void @_RTC_CheckStackVars(
  %a = alloca [1000 x i8], align 16, !msvc.rtc.var !0
  ret void
}

$c = comdat any
define linkonce_odr void @c() noinline optnone "msvc-rtc"="s" comdat {
; CHECK-LABEL: define linkonce_odr void @c(
; CHECK:         call void @_RTC_CheckStackVars(ptr %rtc.frame, ptr @"c$rtcFrameData")
  %a = alloca [10 x i8], align 1, !msvc.rtc.var !0
  ret void
}

; Without the attribute nothing changes.
define void @off() {
; CHECK-LABEL: define void @off(
; CHECK-NEXT:    %a = alloca [10 x i8], align 1
; CHECK-NEXT:    call void @g(ptr %a)
; CHECK-NEXT:    ret void
  %a = alloca [10 x i8], align 1
  call void @g(ptr %a)
  ret void
}

; CHECK-NOT: msvc.rtc.
!0 = !{!"buf", i32 1, null}
!1 = !{!"x", i32 0, null}
!2 = !{!"plain", i32 0, null}
!3 = !{}
