; CL-RTC: cl /RTCu. A variable with a read that may come before its first
; assignment has a flag, which all of its reads test.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

; CHECK-DAG: @"maybe$rtcName$0" = internal constant [2 x i8] c"x\00", align 1

declare void @llvm.fake.use(...)
declare void @g(ptr)
declare i32 @__CxxFrameHandler3(...)

define i32 @maybe(i1 %c) "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @maybe(
; CHECK-NEXT:  entry:
; CHECK-NEXT:    %x.rtc.assigned = alloca i8, align 1
; CHECK-NEXT:    %x = alloca i32, align 4
; CHECK-NEXT:    store i8 1, ptr %x.rtc.assigned, align 1
; CHECK-NEXT:    store i8 0, ptr %x.rtc.assigned, align 1
; CHECK-NEXT:    br i1 %c, label %a, label %b
; CHECK:       a:
; CHECK-NEXT:    store i8 1, ptr %x.rtc.assigned, align 1
; CHECK-NEXT:    store i32 1, ptr %x
; CHECK:       b:
; CHECK-NEXT:    [[F:%.*]] = load i8, ptr %x.rtc.assigned, align 1
; CHECK-NEXT:    [[Z:%.*]] = icmp eq i8 [[F]], 0
; CHECK-NEXT:    br i1 [[Z]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK:       [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"maybe$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK:       [[CONT]]:
; CHECK-NEXT:    %v = load i32, ptr %x
; CHECK-NEXT:    ret i32 %v
entry:
  %x = alloca i32, align 4, !msvc.rtc.var !0
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !1
  br i1 %c, label %a, label %b
a:
  store i32 1, ptr %x
  br label %b
b:
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !2
  %v = load i32, ptr %x, !msvc.rtc.read !2
  ret i32 %v
}

; Assigned before each read, or its address is taken before.
define i32 @assigned() "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @assigned(
; CHECK-NOT:     rtc
; CHECK:         ret i32
  %x = alloca i32, align 4, !msvc.rtc.var !0
  %y = alloca i32, align 4, !msvc.rtc.var !3
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !1
  store i32 1, ptr %x
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !2
  %v = load i32, ptr %x, !msvc.rtc.read !2
  call void (...) @llvm.fake.use(ptr %y), !msvc.rtc.addr !2
  call void @g(ptr %y)
  call void (...) @llvm.fake.use(ptr %y), !msvc.rtc.use !2
  %w = load i32, ptr %y, !msvc.rtc.read !2
  %r = add i32 %v, %w
  ret i32 %r
}

; The code after a try can be reached from a call in it, for cl; the handler
; itself cannot. The report in the handler belongs to its funclet.
define i32 @eh() "msvc-rtc"="u" personality ptr @__CxxFrameHandler3 {
; CHECK-LABEL: define i32 @eh(
; CHECK:       handler:
; CHECK-NEXT:    [[PAD:%.*]] = catchpad within %cs
; CHECK:         call void @_RTC_UninitUse({{.*}}) {{.*}}[ "funclet"(token [[PAD]]) ]
; CHECK:       cont:
; CHECK:         call void @_RTC_UninitUse(ptr @"eh$rtcName${{[01]}}")
entry:
  %x = alloca i32, align 4, !msvc.rtc.var !0
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !1
  invoke void @g(ptr null) to label %ok unwind label %dispatch
ok:
  store i32 1, ptr %x
  br label %cont
dispatch:
  %cs = catchswitch within none [label %handler] unwind to caller
handler:
  %pad = catchpad within %cs [ptr null, i32 64, ptr null]
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !2
  %h = load i32, ptr %x, !msvc.rtc.read !2
  catchret from %pad to label %cont
cont:
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !2
  %v = load i32, ptr %x, !msvc.rtc.read !2
  ret i32 %v
}

define void @handler_only() "msvc-rtc"="u" personality ptr @__CxxFrameHandler3 {
; CHECK-LABEL: define void @handler_only(
; CHECK-NOT:     _RTC_UninitUse
; CHECK:       cont:
entry:
  %x = alloca i32, align 4, !msvc.rtc.var !0
  call void (...) @llvm.fake.use(i32 0), !msvc.rtc.scope !1
  invoke void @g(ptr null) to label %cont unwind label %dispatch
dispatch:
  %cs = catchswitch within none [label %handler] unwind to caller
handler:
  %pad = catchpad within %cs [ptr null, i32 64, ptr null]
  call void (...) @llvm.fake.use(ptr %x), !msvc.rtc.use !2
  %h = load i32, ptr %x, !msvc.rtc.read !2
  catchret from %pad to label %cont
cont:
  ret void
}

; CHECK-NOT: msvc.rtc.
!0 = !{!"x", i32 2, !1}
!1 = distinct !{}
!2 = !{}
!3 = !{!"y", i32 2, !1}
