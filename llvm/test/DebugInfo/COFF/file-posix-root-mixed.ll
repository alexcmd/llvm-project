; RUN: llc < %s | FileCheck %s

; openrt F232: a Windows source name whose root a prefix map replaced by a
; POSIX one (-ffile-prefix-map=D:\w\src=/openrt-src) keeps no backslash: the
; CodeView name uses '/' throughout, as its root does ("/openrt-src/llvm-project\
; compiler-rt\a.cpp" was shown by ASan reports). Both an absolute file name and
; a relative one under a POSIX directory.

; CHECK: .cv_file 1 "/openrt-src/llvm-project/compiler-rt/lib/a.cpp"
; CHECK: .cv_file 2 "/openrt-build/sub/b.h"

target datalayout = "e-m:w-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

define void @f() !dbg !7 {
entry:
  ret void, !dbg !10
}

define void @g() !dbg !11 {
entry:
  ret void, !dbg !12
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!3, !4}

!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "/openrt-src/llvm-project\\compiler-rt\\lib\\a.cpp", directory: "/openrt-build")
!2 = !DIFile(filename: "sub\\b.h", directory: "/openrt-build")
!3 = !{i32 2, !"CodeView", i32 1}
!4 = !{i32 2, !"Debug Info Version", i32 3}
!5 = !DISubroutineType(types: !6)
!6 = !{null}
!7 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 1, type: !5, scopeLine: 1, spFlags: DISPFlagDefinition, unit: !0)
!10 = !DILocation(line: 1, scope: !7)
!11 = distinct !DISubprogram(name: "g", scope: !2, file: !2, line: 2, type: !5, scopeLine: 2, spFlags: DISPFlagDefinition, unit: !0)
!12 = !DILocation(line: 2, scope: !11)
