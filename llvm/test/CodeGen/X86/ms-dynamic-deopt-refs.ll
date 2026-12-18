; cl /dynamicdeopt (MSVC 14.51, observed): .pmd_uniqueid also lists the
; symbols the object refers to without defining them, each as a plain
; external with an ADDR32NB relocation; listed here are those the code or the
; initializers already refer to (no new undefined symbol). In the twin cl
; reaches a TLS variable as &var - &_tls_start, both 64-bit immediates whose
; relocations move to .pmd_uniqueidref (no SECREL).
; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %s -o %t.obj
; RUN: llvm-readobj --sections --relocations %t.obj | FileCheck --check-prefix=MAIN %s
; RUN: sed -e 's/!"x-alt"/!"ms-dynamic-deopt-alt"/' %s > %t.alt.ll
; RUN: llc -mtriple=x86_64-pc-windows-msvc -code-model=large -filetype=obj %t.alt.ll -o %t.alt.obj
; RUN: llvm-readobj --sections --relocations %t.alt.obj | FileCheck --check-prefix=ALT %s

; f, tlsv, p; then _tls_index, ext (code) and extdata (initializer of p).
; MAIN:      Name: .pmd_uniqueid
; MAIN:      RawDataSize: 120
; MAIN:      Relocations [
; MAIN:      IMAGE_REL_AMD64_SECREL tlsv
; MAIN:      .pmd_uniqueid {
; MAIN-NEXT:   0x10 IMAGE_REL_AMD64_ADDR32NB f
; MAIN-NEXT:   0x24 IMAGE_REL_AMD64_ADDR32NB tlsv
; MAIN-NEXT:   0x38 IMAGE_REL_AMD64_ADDR32NB p
; MAIN-DAG:    IMAGE_REL_AMD64_ADDR32NB extdata
; MAIN-DAG:    IMAGE_REL_AMD64_ADDR32NB _tls_index
; MAIN-DAG:    IMAGE_REL_AMD64_ADDR32NB ext ({{[0-9]+}})
; MAIN:      }

; Twin: also _tls_start; fixups for _tls_index, tlsv, _tls_start and ext.
; ALT:       Name: .pmd_uniqueid
; ALT:       RawDataSize: 140
; ALT:       Name: .pmd_uniqueidref
; ALT:       RawDataSize: 132
; ALT:       Relocations [
; ALT-NOT:   IMAGE_REL_AMD64_SECREL
; ALT-NOT:   IMAGE_REL_AMD64_ADDR64 tlsv
; ALT-NOT:   IMAGE_REL_AMD64_ADDR64 _tls_
; ALT-NOT:   IMAGE_REL_AMD64_ADDR64 ext ({{[0-9]+}})
; ALT:       .pmd_uniqueid {
; ALT-DAG:     IMAGE_REL_AMD64_ADDR32NB _tls_start
; ALT-DAG:     IMAGE_REL_AMD64_ADDR32NB _tls_index
; ALT-DAG:     IMAGE_REL_AMD64_ADDR32NB ext ({{[0-9]+}})
; ALT:       .pmd_uniqueidref {
; ALT-NEXT:    0x14 IMAGE_REL_AMD64_ADDR64
; ALT-NEXT:    0x30 IMAGE_REL_AMD64_ADDR64
; ALT-NEXT:    0x4C IMAGE_REL_AMD64_ADDR64
; ALT-NEXT:    0x68 IMAGE_REL_AMD64_ADDR64
; ALT-NEXT:  }

target triple = "x86_64-pc-windows-msvc19.51.0"

@tlsv = dso_local thread_local global i32 7, align 4
@extdata = external global i32
@p = dso_local global ptr @extdata, align 8

declare void @ext(i32)

define dso_local void @f() {
  %v = load i32, ptr @tlsv, align 4
  call void @ext(i32 %v)
  ret void
}

!llvm.module.flags = !{!0, !1}
!0 = !{i32 1, !"ms-dynamic-deopt", !"t.obj"}
!1 = !{i32 1, !"x-alt", i32 1}
