; RUN: llc < %s -mtriple=x86_64-pc-windows-msvc | FileCheck %s

; A setjmp call inside a __try is an invoke; on x64 a NOP follows the call so
; that the return address stays inside the try range. The longjmp target listed
; in .gljmp$y must be the return address of the call, in front of that NOP:
; longjmp to a target that is not in the table ends the process (0xC0000409).

%struct._SETJMP_FLOAT128 = type { [2 x i64] }
@env = dso_local global [16 x %struct._SETJMP_FLOAT128] zeroinitializer, align 16

define dso_local i32 @j_except() personality ptr @__C_specific_handler {
entry:
  %fp = call ptr @llvm.frameaddress.p0(i32 0)
  %r = invoke i32 @_setjmp(ptr nonnull @env, ptr %fp) #0
          to label %cont unwind label %catch.dispatch

cont:
  ret i32 %r

catch.dispatch:
  %cs = catchswitch within none [label %except] unwind to caller

except:
  %cp = catchpad within %cs [ptr null]
  catchret from %cp to label %out

out:
  ret i32 -1
}

; CHECK-LABEL: j_except:
; CHECK:         callq _setjmp
; CHECK-NEXT:  $cfgsj_j_except0:
; CHECK-NEXT:    nop

define dso_local i32 @j_plain() {
entry:
  %fp = call ptr @llvm.frameaddress.p0(i32 0)
  %r = call i32 @_setjmp(ptr nonnull @env, ptr %fp) #0
  ret i32 %r
}

; CHECK-LABEL: j_plain:
; CHECK:         callq _setjmp
; CHECK-NEXT:  $cfgsj_j_plain0:

; CHECK:       .section .gljmp$y,"dr"
; CHECK-NEXT:    .symidx $cfgsj_j_except0
; CHECK-NEXT:    .symidx $cfgsj_j_plain0

declare ptr @llvm.frameaddress.p0(i32)
declare dso_local i32 @_setjmp(ptr, ptr) #0
declare dso_local i32 @__C_specific_handler(...)

attributes #0 = { returns_twice }

!llvm.module.flags = !{!0}
!0 = !{i32 2, !"cfguard", i32 2}
