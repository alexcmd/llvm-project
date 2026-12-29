; CL-RTC: cl /RTCu. A variable with a read that may come before an assignment
; of the bytes it reads gets a flag with one bit per kind of read; only those
; reads test it.
; RUN: opt -passes=msvc-runtime-checks,verify -S < %s | FileCheck %s

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

; CHECK-DAG: @"maybe$rtcName$0" = internal constant [2 x i8] c"x\00", align 1

declare void @llvm.fake.use(...)
declare void @g(ptr)
declare i32 @setjmp(ptr) returns_twice
declare i32 @__CxxFrameHandler3(...)

; Bit 0 is the read of x, bit 1 the use of x as a record: the store sets both.
define i32 @maybe(i1 %c) "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @maybe(
; CHECK: entry:
; CHECK-NEXT:    %x.rtc.assigned = alloca [1 x i64], align 8
; CHECK-NEXT:    %x = alloca i32, align 4
; The flag starts set and is cleared where the block is entered.
; CHECK-NEXT:    store i64 -1, ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    store i64 0, ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    br i1 %c, label %a, label %b
; CHECK-NEXT: a:
; CHECK-NEXT:    [[O:%.*]] = load i64, ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    [[S:%.*]] = or i64 [[O]], 3
; CHECK-NEXT:    store i64 [[S]], ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    store i32 1, ptr %x
; CHECK-NEXT:    br label %b
; CHECK-NEXT: b:
; The use mark is tested first: it asks for one assigned byte.
; CHECK-NEXT:    [[YF:%.*]] = load i64, ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    [[YA:%.*]] = and i64 [[YF]], 2
; CHECK-NEXT:    [[YZ:%.*]] = icmp eq i64 [[YA]], 0
; CHECK-NEXT:    br i1 [[YZ]], label %[[R1:.*]], label %[[C1:.*]]
; CHECK-NEXT: [[R1]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"maybe$rtcName$0")
; CHECK-NEXT:    br label %[[C1]]
; CHECK-NEXT: [[C1]]:
; CHECK-NEXT:    [[MF:%.*]] = load i64, ptr %x.rtc.assigned, align 8
; CHECK-NEXT:    [[MA:%.*]] = and i64 [[MF]], 1
; CHECK-NEXT:    [[MZ:%.*]] = icmp ne i64 [[MA]], 1
; CHECK-NEXT:    br i1 [[MZ]], label %[[R2:.*]], label %[[C2:.*]]
; CHECK-NEXT: [[R2]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"maybe$rtcName$0")
; CHECK-NEXT:    br label %[[C2]]
; CHECK-NEXT: [[C2]]:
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

; A read in a handler is reached from the call that may throw (cl 14.51 reports it), and so is the code after the try.
define i32 @eh() "msvc-rtc"="u" personality ptr @__CxxFrameHandler3 {
; CHECK-LABEL: define i32 @eh(
; CHECK:       handler:
; CHECK-NEXT:    [[PAD:%.*]] = catchpad within %cs
; CHECK:         call void @_RTC_UninitUse({{.*}}) {{.*}}[ "funclet"(token [[PAD]]) ]
; CHECK:       cont:
; CHECK:         call void @_RTC_UninitUse(ptr @"eh$rtcName$0")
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
; CHECK:       handler:
; CHECK:         call void @_RTC_UninitUse({{.*}}) {{.*}}[ "funclet"(token [[PAD:%.*]]) ]
; CHECK-NOT:   _RTC_UninitUse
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

; A member needs its own bytes: s.b reports after s.a was assigned. Bit 0 is
; a copy of the record, bit 1 the read of s.b; the store to s.a sets the first.
; The copy behind the store is not checked: the store assigned a byte of s.
define i32 @members() "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @members(
; CHECK:         [[O:%.*]] = load i64, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[S:%.*]] = or i64 [[O]], 1
; CHECK-NEXT:    store i64 [[S]], ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    store i32 1, ptr %s.a
; CHECK-NEXT:    call void @llvm.memcpy.p0.p0.i64(ptr %t, ptr %s, i64 8, i1 false)
; CHECK-NEXT:    %s.b = getelementptr inbounds { i32, i32 }, ptr %s, i32 0, i32 1
; CHECK-NEXT:    [[F:%.*]] = load i64, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[FB:%.*]] = and i64 [[F]], 2
; CHECK-NEXT:    [[FZ:%.*]] = icmp ne i64 [[FB]], 2
; CHECK-NEXT:    br i1 [[FZ]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK-NEXT: [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"members$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK-NEXT: [[CONT]]:
; CHECK-NEXT:    %v = load i32, ptr %s.b
; CHECK-NEXT:    ret i32 %v
  %s = alloca { i32, i32 }, align 4, !msvc.rtc.var !4
  %t = alloca { i32, i32 }, align 4
  %s.a = getelementptr inbounds { i32, i32 }, ptr %s, i32 0, i32 0
  store i32 1, ptr %s.a
  call void @llvm.memcpy.p0.p0.i64(ptr %t, ptr %s, i64 8, i1 false), !msvc.rtc.read !5
  %s.b = getelementptr inbounds { i32, i32 }, ptr %s, i32 0, i32 1
  %v = load i32, ptr %s.b, !msvc.rtc.read !2
  ret i32 %v
}

; A copy of a record that nothing was assigned to reports.
define void @copy() "msvc-rtc"="u" {
; CHECK-LABEL: define void @copy(
; CHECK: entry:
; CHECK-NEXT:    %u.rtc.assigned = alloca [1 x i64], align 8
; CHECK-NEXT:    %u = alloca { i32, i32 }, align 4
; CHECK-NEXT:    %v = alloca { i32, i32 }, align 4
; CHECK-NEXT:    store i64 -1, ptr %u.rtc.assigned, align 8
; CHECK-NEXT:    [[F:%.*]] = load i64, ptr %u.rtc.assigned, align 8
; CHECK-NEXT:    [[A:%.*]] = and i64 [[F]], 1
; CHECK-NEXT:    [[Z:%.*]] = icmp eq i64 [[A]], 0
; CHECK-NEXT:    br i1 [[Z]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK-NEXT: [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"copy$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK-NEXT: [[CONT]]:
; CHECK-NEXT:    call void @llvm.memcpy.p0.p0.i64(ptr %v, ptr %u, i64 8, i1 false)
  %u = alloca { i32, i32 }, align 4, !msvc.rtc.var !11
  %v = alloca { i32, i32 }, align 4
  call void @llvm.memcpy.p0.p0.i64(ptr %v, ptr %u, i64 8, i1 false), !msvc.rtc.read !5
  ret void
}

; Variables declared in the body of a switch: their block is never entered and
; cl never reports them.
define i32 @switch_body(i32 %n) "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @switch_body(
; CHECK-NOT:     rtc
  %x = alloca i32, align 4, !msvc.rtc.var !6
  switch i32 %n, label %c1 [
    i32 0, label %c0
  ]
c0:
  store i32 1, ptr %x
  br label %c1
c1:
  %v = load i32, ptr %x, !msvc.rtc.read !2
  ret i32 %v
}

; After a call that returns twice the variables count as assigned: the flags of
; the function are set before the call, and a read behind it is not checked
; (x gets no flag at all). The read of y has a path without the call.
define i32 @returns_twice(i1 %c, ptr %p) "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @returns_twice(
; CHECK-NOT:     x.rtc.assigned
; CHECK: entry:
; CHECK-NEXT:    %y.rtc.assigned = alloca [1 x i64], align 8
; CHECK-NEXT:    %x = alloca i32, align 4
; CHECK-NEXT:    %y = alloca i32, align 4
; CHECK-NEXT:    store i64 -1, ptr %y.rtc.assigned, align 8
; CHECK-NEXT:    br i1 %c, label %sj, label %short
; CHECK-NEXT: sj:
; CHECK-NEXT:    store i64 -1, ptr %y.rtc.assigned, align 8
; CHECK-NEXT:    %r = call i32 @setjmp(ptr %p)
; CHECK-NEXT:    %v = load i32, ptr %x
; CHECK-NEXT:    ret i32 %v
; CHECK-NEXT: short:
; CHECK-NEXT:    [[F:%.*]] = load i64, ptr %y.rtc.assigned, align 8
; CHECK-NEXT:    [[A:%.*]] = and i64 [[F]], 1
; CHECK-NEXT:    [[Z:%.*]] = icmp ne i64 [[A]], 1
; CHECK-NEXT:    br i1 [[Z]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK-NEXT: [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"returns_twice$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK-NEXT: [[CONT]]:
; CHECK-NEXT:    %w = load i32, ptr %y
; CHECK-NEXT:    ret i32 %w
entry:
  %x = alloca i32, align 4, !msvc.rtc.var !7
  %y = alloca i32, align 4, !msvc.rtc.var !12
  br i1 %c, label %sj, label %short
sj:
  %r = call i32 @setjmp(ptr %p)
  %v = load i32, ptr %x, !msvc.rtc.read !2
  ret i32 %v
short:
  %w = load i32, ptr %y, !msvc.rtc.read !2
  ret i32 %w
}

; A read of a bit-field, or a copy of the variable, is not checked after an
; assignment to a bit-field of it (cl 14.51: t2, t4 of rr\q\q3.cpp).
define i32 @bitfield() "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @bitfield(
; CHECK-NOT:     _RTC_UninitUse
  %b = alloca i32, align 4, !msvc.rtc.var !8
  call void @g(ptr null)
  store i32 1, ptr %b, !msvc.rtc.bits !2
  call void (...) @llvm.fake.use(ptr %b), !msvc.rtc.use !2
  %v = load i32, ptr %b, !msvc.rtc.read !2, !msvc.rtc.bits !2
  ret i32 %v
}

; A copy or a fill of zero bytes assigns nothing and adds no code.
define i32 @zero(i1 %c, ptr %p) "msvc-rtc"="u" {
; CHECK-LABEL: define i32 @zero(
; CHECK: entry:
; CHECK-NEXT:    %s.rtc.assigned = alloca [1 x i64], align 8
; CHECK-NEXT:    %s = alloca i32, align 4
; CHECK-NEXT:    store i64 -1, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    br i1 %c, label %a, label %b
; CHECK-NEXT: a:
; CHECK-NEXT:    call void @llvm.memcpy.p0.p0.i64(ptr %s, ptr %p, i64 0, i1 false)
; CHECK-NEXT:    call void @llvm.memset.p0.i64(ptr %s, i8 0, i64 0, i1 false)
; CHECK-NEXT:    [[O:%.*]] = load i64, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[S:%.*]] = or i64 [[O]], 1
; CHECK-NEXT:    store i64 [[S]], ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    store i32 1, ptr %s
; CHECK-NEXT:    br label %b
; CHECK-NEXT: b:
; CHECK-NEXT:    [[F:%.*]] = load i64, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[A:%.*]] = and i64 [[F]], 1
; CHECK-NEXT:    [[Z:%.*]] = icmp ne i64 [[A]], 1
; CHECK-NEXT:    br i1 [[Z]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK-NEXT: [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"zero$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK-NEXT: [[CONT]]:
; CHECK-NEXT:    %v = load i32, ptr %s
; CHECK-NEXT:    ret i32 %v
entry:
  %s = alloca i32, align 4, !msvc.rtc.var !13
  br i1 %c, label %a, label %b
a:
  call void @llvm.memcpy.p0.p0.i64(ptr %s, ptr %p, i64 0, i1 false)
  call void @llvm.memset.p0.i64(ptr %s, i8 0, i64 0, i1 false)
  store i32 1, ptr %s
  br label %b
b:
  %v = load i32, ptr %s, !msvc.rtc.read !2
  ret i32 %v
}

; A variable that is built in the return slot: the return reads it as a whole,
; and nothing assigns it, so the read reports.
define void @slot(ptr noalias %slot, i1 %c) "msvc-rtc"="u" {
; CHECK-LABEL: define void @slot(
; CHECK: entry:
; CHECK-NEXT:    %s.rtc.assigned = alloca [1 x i64], align 8
; CHECK-NEXT:    store i64 -1, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[F:%.*]] = load i64, ptr %s.rtc.assigned, align 8
; CHECK-NEXT:    [[A:%.*]] = and i64 [[F]], 1
; CHECK-NEXT:    [[Z:%.*]] = icmp eq i64 [[A]], 0
; CHECK-NEXT:    br i1 [[Z]], label %[[REPORT:.*]], label %[[CONT:.*]]
; CHECK-NEXT: [[REPORT]]:
; CHECK-NEXT:    call void @_RTC_UninitUse(ptr @"slot$rtcName$0")
; CHECK-NEXT:    br label %[[CONT]]
; CHECK-NEXT: [[CONT]]:
; CHECK-NEXT:    ret void
  call void (...) @llvm.fake.use(ptr %slot), !msvc.rtc.sret !9
  call void (...) @llvm.fake.use(ptr %slot), !msvc.rtc.read !5
  ret void
}

; CHECK-NOT: msvc.rtc.
!0 = !{!"x", i32 2, !1}
!1 = distinct !{}
!2 = !{}
!3 = !{!"y", i32 2, !1}
!4 = !{!"s", i32 2, null}
!5 = !{i64 8}
!6 = !{!"x", i32 2, !10}
!7 = !{!"x", i32 2, null}
!8 = !{!"b", i32 2, null}
!9 = !{!"s", null, i64 8}
!10 = distinct !{}
!11 = !{!"u", i32 2, null}
!12 = !{!"y", i32 2, null}
!13 = !{!"s", i32 2, null}
