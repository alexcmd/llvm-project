; The x86 C++ EH handler thunk is named after the parent's symbol as the object
; file has it, without a global prefix of its own (cl 19.44: __ehhandler$_cf,
; __ehhandler$_sf@0, __ehhandler$@ff@0, __ehhandler$?f@@YAXXZ).
; RUN: llc -mtriple=i686-pc-windows-msvc < %s | FileCheck %s

; CHECK-DAG: .safeseh {{"?}}__ehhandler$?f@@YAXXZ{{"?}}
; CHECK-DAG: .safeseh {{"?}}__ehhandler$_cf{{"?}}
; CHECK-DAG: .safeseh {{"?}}__ehhandler$_sf@0{{"?}}
; CHECK-DAG: .safeseh {{"?}}__ehhandler$@ff@0{{"?}}

declare void @g()
declare i32 @__CxxFrameHandler3(...)

define void @"\01?f@@YAXXZ"() personality ptr @__CxxFrameHandler3 {
  invoke void @g() to label %return unwind label %unwind
return:
  ret void
unwind:
  %pad = cleanuppad within none []
  call void @g() [ "funclet"(token %pad) ]
  cleanupret from %pad unwind to caller
}

define void @cf() personality ptr @__CxxFrameHandler3 {
  invoke void @g() to label %return unwind label %unwind
return:
  ret void
unwind:
  %pad = cleanuppad within none []
  call void @g() [ "funclet"(token %pad) ]
  cleanupret from %pad unwind to caller
}

define x86_stdcallcc void @sf() personality ptr @__CxxFrameHandler3 {
  invoke void @g() to label %return unwind label %unwind
return:
  ret void
unwind:
  %pad = cleanuppad within none []
  call void @g() [ "funclet"(token %pad) ]
  cleanupret from %pad unwind to caller
}

define x86_fastcallcc void @ff() personality ptr @__CxxFrameHandler3 {
  invoke void @g() to label %return unwind label %unwind
return:
  ret void
unwind:
  %pad = cleanuppad within none []
  call void @g() [ "funclet"(token %pad) ]
  cleanupret from %pad unwind to caller
}
