; openrt F233: LF_BUILDINFO cwd and source entries follow the rule of the file
; checksums (F232): under a POSIX root (a prefix map or compilation dir such as
; "/openrt-src") the rest of the name takes '/' too; every compiler-rt object
; had "/openrt-src/llvm-project\compiler-rt\lib\a.cpp". A Windows name stays as
; given (cl 14.51 writes the source as spelled on its command line).

; RUN: split-file %s %t
; RUN: llc -filetype=obj %t/abs.ll -o %t/abs.o
; RUN: llvm-pdbutil dump %t/abs.o -types | FileCheck %s --check-prefix=ABS
; RUN: llc -filetype=obj %t/rel.ll -o %t/rel.o
; RUN: llvm-pdbutil dump %t/rel.o -types | FileCheck %s --check-prefix=REL
; RUN: llc -filetype=obj %t/win.ll -o %t/win.o
; RUN: llvm-pdbutil dump %t/win.o -types | FileCheck %s --check-prefix=WIN

; ABS: LF_BUILDINFO
; ABS-NEXT: 0x{{.*}}: `/openrt-build`
; ABS-NEXT: 0x{{.*}}: ``
; ABS-NEXT: 0x{{.*}}: `/openrt-src/llvm-project/compiler-rt/lib/a.cpp`

; REL: LF_BUILDINFO
; REL-NEXT: 0x{{.*}}: `/openrt-build`
; REL-NEXT: 0x{{.*}}: ``
; REL-NEXT: 0x{{.*}}: `runtimes/sub/b.cpp`

; WIN: LF_BUILDINFO
; WIN-NEXT: 0x{{.*}}: `D:\build`
; WIN-NEXT: 0x{{.*}}: ``
; WIN-NEXT: 0x{{.*}}: `D:/src\x.cpp`

;--- abs.ll
target triple = "x86_64-pc-windows-msvc"
define void @f() !dbg !5 {
  ret void, !dbg !6
}
!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}
!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "/openrt-src/llvm-project\\compiler-rt\\lib\\a.cpp", directory: "/openrt-build")
!2 = !{i32 2, !"CodeView", i32 1}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = !DISubroutineType(types: !{null})
!5 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 1, type: !4, scopeLine: 1, spFlags: DISPFlagDefinition, unit: !0)
!6 = !DILocation(line: 1, scope: !5)

;--- rel.ll
target triple = "x86_64-pc-windows-msvc"
define void @f() !dbg !5 {
  ret void, !dbg !6
}
!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}
!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "runtimes\\sub\\b.cpp", directory: "/openrt-build")
!2 = !{i32 2, !"CodeView", i32 1}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = !DISubroutineType(types: !{null})
!5 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 1, type: !4, scopeLine: 1, spFlags: DISPFlagDefinition, unit: !0)
!6 = !DILocation(line: 1, scope: !5)

;--- win.ll
target triple = "x86_64-pc-windows-msvc"
define void @f() !dbg !5 {
  ret void, !dbg !6
}
!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}
!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "D:/src\\x.cpp", directory: "D:\\build")
!2 = !{i32 2, !"CodeView", i32 1}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = !DISubroutineType(types: !{null})
!5 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 1, type: !4, scopeLine: 1, spFlags: DISPFlagDefinition, unit: !0)
!6 = !DILocation(line: 1, scope: !5)
