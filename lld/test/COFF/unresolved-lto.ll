; REQUIRES: x86
; RUN: rm -fr %t
; RUN: mkdir %t
; RUN: llc -filetype=obj -o %t/main.obj %s
; RUN: opt -thinlto-bc -o %t/foo.obj %S/Inputs/lto-dep.ll
; RUN: env LLD_IN_TEST=1 not lld-link -lldsavetemps -out:%t/main.exe -entry:main \
; RUN:   -subsystem:console %t/main.obj %t/foo.obj 2>&1 | FileCheck %s
; RUN: ls %t | sort | FileCheck --check-prefix=FILE %s
; RUN: ls %t | count 2

; Check that the undefined symbol is reported, and that only the two
; object files we created are present in the directory (indicating that
; LTO did not run).
; CHECK: {{.*}}main.obj : error LNK2019: unresolved external symbol bar referenced in function main
; CHECK-NEXT: {{.*}}main.exe : fatal error LNK1120: 1 unresolved externals
; FILE: foo.obj
; FILE: main.obj

target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-pc-windows-msvc"

define i32 @main() {
  call void @foo()
  call void @bar()
  ret i32 0
}

declare void @bar()
declare void @foo()
