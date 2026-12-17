; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=i686-pc-windows-msvc -filetype=obj < %s -o - | llvm-readobj --symbols - | FileCheck %s --check-prefix=OBJ

; The local symbols of the 32-bit x86 EH tables have the names cl 19.51 gives
; them. cl for
;   int a3() { D d; try { g(); } catch (int e) { return e; } catch (...) {} }
; has __ehfuncinfo$, __unwindtable$, __tryblocktable$ and, numbered after two
; handlers, one end of a try block and one unwind funclet,
; __catchsym$?a3@@YAHXZ$4; a function with __try has __sehtable$_s1. The
; funclets are __catch$?a3@@YAHXZ$0, ...$1 and __unwindfunclet$?a3@@YAHXZ$3.

%struct.D = type { i32 }
@"??_7type_info@@6B@" = external constant ptr
@"??_R0H@8" = linkonce_odr global { ptr, ptr, [3 x i8] } { ptr @"??_7type_info@@6B@", ptr null, [3 x i8] c".H\00" }

declare void @g()
declare x86_thiscallcc void @"??1D@@QAE@XZ"(ptr) nounwind
declare i32 @__CxxFrameHandler3(...)
declare i32 @_except_handler3(...)

define void @"?a3@@YAHXZ"() personality ptr @__CxxFrameHandler3 {
entry:
  %d = alloca %struct.D, align 4
  %e = alloca i32, align 4
  invoke void @g()
          to label %cont unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %catch.int, label %catch.all] unwind label %cleanup

catch.int:
  %cp1 = catchpad within %cs [ptr @"??_R0H@8", i32 0, ptr %e]
  catchret from %cp1 to label %cont

catch.all:
  %cp2 = catchpad within %cs [ptr null, i32 64, ptr null]
  catchret from %cp2 to label %cont

cont:
  call x86_thiscallcc void @"??1D@@QAE@XZ"(ptr %d)
  ret void

cleanup:
  %cl = cleanuppad within none []
  call x86_thiscallcc void @"??1D@@QAE@XZ"(ptr %d) [ "funclet"(token %cl) ]
  cleanupret from %cl unwind to caller
}

; cl numbers for
;   void nested() { try { g(); try { g(); } catch (int) { g(); } }
;                   catch (...) { D z; g(); try { g(); } catch (int) { g(); } } }
; the handlers in the body of a try block first (0, then 1 for the end of that
; block), then its own (2), then those in that handler (3).
define void @nested() personality ptr @__CxxFrameHandler3 {
entry:
  %z = alloca %struct.D, align 4
  invoke void @g()
          to label %try.inner unwind label %dispatch.outer

try.inner:
  invoke void @g()
          to label %cont unwind label %dispatch.inner

dispatch.inner:
  %cs1 = catchswitch within none [label %catch.inner] unwind label %dispatch.outer

catch.inner:
  %cp1 = catchpad within %cs1 [ptr @"??_R0H@8", i32 0, ptr null]
  invoke void @g() [ "funclet"(token %cp1) ]
          to label %ret.inner unwind label %dispatch.outer

ret.inner:
  catchret from %cp1 to label %cont

dispatch.outer:
  %cs2 = catchswitch within none [label %catch.outer] unwind to caller

catch.outer:
  %cp2 = catchpad within %cs2 [ptr null, i32 64, ptr null]
  invoke void @g() [ "funclet"(token %cp2) ]
          to label %try.handler unwind label %cleanup

try.handler:
  invoke void @g() [ "funclet"(token %cp2) ]
          to label %ret.outer unwind label %dispatch.handler

dispatch.handler:
  %cs3 = catchswitch within %cp2 [label %catch.handler] unwind label %cleanup

catch.handler:
  %cp3 = catchpad within %cs3 [ptr @"??_R0H@8", i32 0, ptr null]
  catchret from %cp3 to label %ret.outer

ret.outer:
  catchret from %cp2 to label %cont

cleanup:
  %cl = cleanuppad within %cp2 []
  call x86_thiscallcc void @"??1D@@QAE@XZ"(ptr %z) [ "funclet"(token %cl) ]
  cleanupret from %cl unwind to caller

cont:
  ret void
}

define i32 @s1() personality ptr @_except_handler3 {
entry:
  invoke void @g()
          to label %cont unwind label %dispatch

dispatch:
  %cs = catchswitch within none [label %except] unwind to caller

except:
  %cp = catchpad within %cs [ptr @filt]
  catchret from %cp to label %cont

cont:
  ret i32 0
}

define internal i32 @filt() {
  ret i32 1
}

; CHECK-DAG:  "__catch$?a3@@YAHXZ$0":
; CHECK-DAG:  "__catch$?a3@@YAHXZ$1":
; CHECK-DAG:  "__unwindfunclet$?a3@@YAHXZ$3":
; CHECK:      "__ehfuncinfo$?a3@@YAHXZ":
; CHECK-NEXT: "L__ehtable$?a3@@YAHXZ":
; CHECK-NEXT: .long 429065506
; CHECK:      .long "__unwindtable$?a3@@YAHXZ"
; CHECK:      .long "__tryblocktable$?a3@@YAHXZ"
; CHECK:      "__unwindtable$?a3@@YAHXZ":
; CHECK-NEXT: .long -1
; CHECK-NEXT: .long "__unwindfunclet$?a3@@YAHXZ$3"
; CHECK:      "__tryblocktable$?a3@@YAHXZ":
; CHECK:      .long "__catchsym$?a3@@YAHXZ$4"
; CHECK:      "__catchsym$?a3@@YAHXZ$4":
; CHECK-NEXT: .long 0
; CHECK-NEXT: .long "??_R0H@8"
; CHECK-NEXT: .long {{.*}}
; CHECK-NEXT: .long "__catch$?a3@@YAHXZ$0"
; CHECK-NEXT: .long 64
; CHECK-NEXT: .long 0
; CHECK-NEXT: .long 0
; CHECK-NEXT: .long "__catch$?a3@@YAHXZ$1"

; CHECK:      __catch$_nested$0:
; CHECK-NEXT: LBB1_{{[0-9]+}}: {{.*}}%catch.inner
; CHECK:      __catch$_nested$2:
; CHECK-NEXT: LBB1_{{[0-9]+}}: {{.*}}%catch.outer
; CHECK:      __catch$_nested$3:
; CHECK-NEXT: LBB1_{{[0-9]+}}: {{.*}}%catch.handler
; CHECK:      __unwindfunclet$_nested$6:
; CHECK:      __unwindtable$_nested:

; CHECK:      __sehtable$_s1:
; CHECK-NEXT: L__ehtable$s1:
; CHECK-NEXT: .long -1
; CHECK-NEXT: .long _filt

; OBJ-DAG: Name: __ehfuncinfo$?a3@@YAHXZ
; OBJ-DAG: Name: __unwindtable$?a3@@YAHXZ
; OBJ-DAG: Name: __tryblocktable$?a3@@YAHXZ
; OBJ-DAG: Name: __catchsym$?a3@@YAHXZ$4
; OBJ-DAG: Name: __catch$?a3@@YAHXZ$0
; OBJ-DAG: Name: __unwindfunclet$?a3@@YAHXZ$3
; OBJ-DAG: Name: __sehtable$_s1
