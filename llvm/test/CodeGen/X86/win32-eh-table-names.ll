; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s
; RUN: llc -mtriple=i686-pc-windows-msvc -filetype=obj < %s -o - | llvm-readobj --symbols - | FileCheck %s --check-prefix=OBJ

; The local symbols of the 32-bit x86 EH tables have the names cl 19.51 gives
; them. cl for
;   int a3() { D d; try { g(); } catch (int e) { return e; } catch (...) {} }
; has __ehfuncinfo$, __unwindtable$, __tryblocktable$ and, numbered after two
; handlers, one end of a try block and one unwind funclet,
; __catchsym$?a3@@YAHXZ$4; a function with __try has __sehtable$_s1.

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

; CHECK:      "__ehfuncinfo$?a3@@YAHXZ":
; CHECK-NEXT: "L__ehtable$?a3@@YAHXZ":
; CHECK-NEXT: .long 429065506
; CHECK:      .long "__unwindtable$?a3@@YAHXZ"
; CHECK:      .long "__tryblocktable$?a3@@YAHXZ"
; CHECK:      "__unwindtable$?a3@@YAHXZ":
; CHECK:      "__tryblocktable$?a3@@YAHXZ":
; CHECK:      .long "__catchsym$?a3@@YAHXZ$4"
; CHECK:      "__catchsym$?a3@@YAHXZ$4":
; CHECK-NEXT: .long 0
; CHECK-NEXT: .long "??_R0H@8"

; CHECK:      __sehtable$_s1:
; CHECK-NEXT: L__ehtable$s1:
; CHECK-NEXT: .long -1
; CHECK-NEXT: .long _filt

; OBJ-DAG: Name: __ehfuncinfo$?a3@@YAHXZ
; OBJ-DAG: Name: __unwindtable$?a3@@YAHXZ
; OBJ-DAG: Name: __tryblocktable$?a3@@YAHXZ
; OBJ-DAG: Name: __catchsym$?a3@@YAHXZ$4
; OBJ-DAG: Name: __sehtable$_s1
