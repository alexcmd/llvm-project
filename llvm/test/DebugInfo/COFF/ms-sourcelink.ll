; cl /sourcelink<file>: the file's text in !llvm.ms.sourcelink becomes an
; LF_STRING_ID named by an S_SOURCELINK (0x117e) after the S_BUILDINFO, as
; MSVC 14.51 writes it.
; RUN: llc -filetype=obj -mtriple x86_64-pc-windows-msvc %s -o %t.o
; RUN: llvm-readobj --codeview %t.o | FileCheck %s

; cl /Z7 /sourcelink (F223 probe D:\tmp\ort\f223\sl): the string comes
; right after the LF_BUILDINFO in .debug$T; llvm-readobj prints the types first.
; CHECK:      BuildInfo (0x{{[0-9A-F]+}}) {
; CHECK:      }
; CHECK-NEXT: StringId (0x{{[0-9A-F]+}}) {
; CHECK-NEXT:   TypeLeafKind: LF_STRING_ID (0x1605)
; CHECK-NEXT:   Id: 0x0
; CHECK-NEXT:   StringData: {"documents":{"D:\\*":"https://example.invalid/*"}}
; CHECK-NEXT: }

; CHECK:      BuildInfoSym {
; CHECK-NEXT:   Kind: S_BUILDINFO (0x114C)
; CHECK:      }
; CHECK-NEXT: UnknownSym {
; CHECK-NEXT:   Kind: S_SOURCELINK (0x117E)
; CHECK-NEXT:   Length: 8
; CHECK-NEXT: }

source_filename = "D:\5Csrc\5Cfoo.cpp"
target triple = "x86_64-pc-windows-msvc19.51.0"

define i32 @"?foo@@YAHXZ"() !dbg !10 {
entry:
  ret i32 42, !dbg !14
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!7, !8}
!llvm.ms.sourcelink = !{!15}

!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: FullDebug, enums: !2)
!1 = !DIFile(filename: "D:\5Csrc\5Cfoo.cpp", directory: "D:\5Csrc")
!2 = !{}
!7 = !{i32 2, !"CodeView", i32 1}
!8 = !{i32 2, !"Debug Info Version", i32 3}
!10 = distinct !DISubprogram(name: "foo", linkageName: "?foo@@YAHXZ", scope: !1, file: !1, line: 1, type: !11, scopeLine: 1, flags: DIFlagPrototyped, spFlags: DISPFlagDefinition, unit: !0, retainedNodes: !2)
!11 = !DISubroutineType(types: !12)
!12 = !{!13}
!13 = !DIBasicType(name: "int", size: 32, align: 32, encoding: DW_ATE_signed)
!14 = !DILocation(line: 2, scope: !10)
!15 = !{!"{\22documents\22:{\22D:\5C\5C*\22:\22https://example.invalid/*\22}}"}
