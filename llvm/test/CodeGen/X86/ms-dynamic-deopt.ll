; cl /dynamicdeopt (MSVC 14.51, observed): .pmd_uniqueid lists each defined
; function and variable as {first 16 bytes of SHA-256(name [+ "t.obj" when
; internal]), ADDR32NB}; .pmd_optdep (optimized object only) gives per
; function the functions it was inlined into (kind 0) and itself (kind 5).
; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %s -o %t.obj
; RUN: llvm-readobj --sections --section-data --relocations --symbols %t.obj | FileCheck %s
; RUN: sed -e 's/!100 = !{i32 1, !"ms-dynamic-deopt-alt", i32 1}/!100 = !{i32 1, !"x", i32 1}/' %s > %t.main.ll
; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %t.main.ll -o %t.main.obj
; RUN: llvm-readobj --sections --section-data %t.main.obj | FileCheck --check-prefix=MAIN %s
; Without inlining there is no .pmd_optdep.
; RUN: sed -e 's/"ms-dynamic-deopt-alt"/"ms-dynamic-deopt-no-inline"/' %s > %t.noinl.ll
; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %t.noinl.ll -o %t.noinl.obj
; RUN: llvm-readobj --sections %t.noinl.obj | FileCheck --check-prefix=NOINL %s
; The twin as clang-cl compiles it (-mcmodel=large): each movabs of a named
; symbol loses its relocation to .pmd_uniqueidref {id, n, n x {ADDR64 site,
; kind, target id}}; .pmd_uniqueid also lists the symbols reached (ext).
; RUN: llc -mtriple=x86_64-pc-windows-msvc -code-model=large -filetype=obj %s -o %t.large.obj
; RUN: llvm-readobj --sections --relocations %t.large.obj | FileCheck --check-prefix=LARGE %s
; RUN: sed -e 's/"ms-dynamic-deopt"/"y"/' %s > %t.off.ll
; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %t.off.ll -o %t.off.obj
; RUN: llvm-readobj --sections %t.off.obj | FileCheck --check-prefix=OFF %s

; The twin (ms-dynamic-deopt-alt): .pmd_uniqueid only.
; CHECK-NOT: .pmd_optdep
; CHECK:      Name: .pmd_uniqueid
; CHECK:      Characteristics [ (0x40100040)
; CHECK:      SectionData (
; CHECK-NEXT:   0000: 2C7B7DB5 1DDEF798 73BC8DC5 EF4CD747
; CHECK-NEXT:   0010: 00000000 BE7D8319 B67B8243 D4096E9E
; CHECK-NEXT:   0020: D85527E3 00000000 FDEF4454 FEF0CE6E
; CHECK-NEXT:   0030: FE2014FA 4A4E1653 00000000 BF94B63F
; CHECK-NEXT:   0040: 3FEC2E26 0DF529A3 B4C1F140 00000000
; CHECK:      Section ({{[0-9]+}}) .pmd_uniqueid {
; CHECK-NEXT:   0x10 IMAGE_REL_AMD64_ADDR32NB ?s1@@YAHH@Z
; CHECK-NEXT:   0x24 IMAGE_REL_AMD64_ADDR32NB ?user@@YAHH@Z
; CHECK-NEXT:   0x38 IMAGE_REL_AMD64_ADDR32NB ?g@@3HA
; CHECK-NEXT:   0x4C IMAGE_REL_AMD64_ADDR32NB ?gs@@3HA
; CHECK-NEXT:   0x60 IMAGE_REL_AMD64_ADDR32NB ext
; CHECK-NEXT: }
; CHECK:      Name: __g_dd_uniqueid
; CHECK:      StorageClass: Static

; MAIN:      Name: .pmd_optdep
; MAIN:      Characteristics [ (0x40100040)
; MAIN:      SectionData (
; MAIN-NEXT:   0000: 2C7B7DB5 1DDEF798 73BC8DC5 EF4CD747
; MAIN-NEXT:   0010: 02000000 00BE7D83 19B67B82 43D4096E
; MAIN-NEXT:   0020: 9ED85527 E3052C7B 7DB51DDE F79873BC
; MAIN-NEXT:   0030: 8DC5EF4C D747BE7D 8319B67B 8243D409
; MAIN-NEXT:   0040: 6E9ED855 27E30100 000005BE 7D8319B6
; MAIN-NEXT:   0050: 7B8243D4 096E9ED8 5527E3
; MAIN:      Name: .pmd_uniqueid

; NOINL-NOT:  .pmd_optdep
; NOINL:      Name: .pmd_uniqueid
; NOINL-NOT:  .pmd_optdep

; LARGE:      Name: .pmd_uniqueid
; LARGE:      RawDataSize: 100
; LARGE:      Name: .pmd_uniqueidref
; LARGE:      RawDataSize: 124
; LARGE:      Characteristics [ (0x40100040)
; LARGE:      Relocations [
; LARGE-NOT:  IMAGE_REL_AMD64_ADDR64 ext
; LARGE-NOT:  IMAGE_REL_AMD64_ADDR64 ?gs@@3HA
; LARGE:      .pmd_uniqueidref {
; LARGE-NEXT:   0x14 IMAGE_REL_AMD64_ADDR64
; LARGE-NEXT:   0x44 IMAGE_REL_AMD64_ADDR64
; LARGE-NEXT:   0x60 IMAGE_REL_AMD64_ADDR64
; LARGE-NEXT: }

; OFF-NOT: .pmd_

target triple = "x86_64-pc-windows-msvc19.51.0"

@"?g@@3HA" = dso_local global i32 1, align 4
@"?gs@@3HA" = internal global i32 2, align 4
@.str = private unnamed_addr constant [2 x i8] c"x\00", align 1

declare void @ext(ptr)

define internal void @"?s1@@YAHH@Z"() !dbg !10 {
  call void @ext(ptr @.str), !dbg !14
  ret void, !dbg !14
}

define dso_local i32 @"?user@@YAHH@Z"(i32 %x) !dbg !20 {
  call void @ext(ptr @"?gs@@3HA"), !dbg !22
  ret i32 %x, !dbg !21
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!7, !8, !99, !100}

!0 = distinct !DICompileUnit(language: DW_LANG_C_plus_plus, file: !1, producer: "clang", isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "t.cpp", directory: "D:\5Csrc")
!7 = !{i32 2, !"CodeView", i32 1}
!8 = !{i32 2, !"Debug Info Version", i32 3}
!99 = !{i32 1, !"ms-dynamic-deopt", !"t.obj"}
!100 = !{i32 1, !"ms-dynamic-deopt-alt", i32 1}
!10 = distinct !DISubprogram(name: "s1", linkageName: "?s1@@YAHH@Z", scope: !1, file: !1, line: 1, type: !11, scopeLine: 1, spFlags: DISPFlagLocalToUnit | DISPFlagDefinition | DISPFlagOptimized, unit: !0)
!11 = !DISubroutineType(types: !12)
!12 = !{null}
!14 = !DILocation(line: 1, scope: !10)
!20 = distinct !DISubprogram(name: "user", linkageName: "?user@@YAHH@Z", scope: !1, file: !1, line: 2, type: !11, scopeLine: 2, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0)
!21 = !DILocation(line: 2, scope: !20)
!22 = !DILocation(line: 1, scope: !10, inlinedAt: !21)
