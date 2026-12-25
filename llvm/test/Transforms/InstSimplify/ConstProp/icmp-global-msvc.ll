; An MSVC linker can give two symbols one address: /ALTERNATENAME makes an
; undefined symbol another one, /OPT:ICF folds identical functions even when
; their address is taken. MSVC folds no comparison of two symbols; here those
; that cannot be equal are still folded.
; RUN: opt -passes=instsimplify -mtriple=x86_64-pc-windows-msvc -S < %s | FileCheck %s --check-prefixes=CHECK,MSVC
; RUN: opt -passes=instsimplify -mtriple=x86_64-pc-linux-gnu -S < %s | FileCheck %s --check-prefixes=CHECK,OTHER
; RUN: opt -passes=instsimplify -mtriple=x86_64-pc-windows-gnu -S < %s | FileCheck %s --check-prefixes=CHECK,OTHER

@decl1 = external global i32
@decl2 = external global i32
@def1 = global i32 1
@def2 = global i32 2
@const1 = constant i32 3
@const2 = constant i32 3
@local = internal global i32 4

declare void @fdecl1()
declare void @fdecl2()
define void @fdef1() {
  ret void
}
define void @fdef2() {
  ret void
}
define internal void @flocal() {
  ret void
}

; CHECK-LABEL: @fn_decl_decl(
; MSVC-NEXT:     [[C:%.*]] = icmp eq ptr @fdecl1, @fdecl2
; MSVC-NEXT:     ret i1 [[C]]
; OTHER-NEXT:    ret i1 false
define i1 @fn_decl_decl() {
  %c = icmp eq ptr @fdecl1, @fdecl2
  ret i1 %c
}

; CHECK-LABEL: @fn_decl_def(
; MSVC-NEXT:     [[C:%.*]] = icmp ne ptr @fdecl1, @fdef1
; MSVC-NEXT:     ret i1 [[C]]
; OTHER-NEXT:    ret i1 true
define i1 @fn_decl_def() {
  %c = icmp ne ptr @fdecl1, @fdef1
  ret i1 %c
}

; CHECK-LABEL: @fn_def_def(
; MSVC-NEXT:     [[C:%.*]] = icmp eq ptr @fdef1, @fdef2
; OTHER-NEXT:    ret i1 false
define i1 @fn_def_def() {
  %c = icmp eq ptr @fdef1, @fdef2
  ret i1 %c
}

; CHECK-LABEL: @fn_def_local(
; MSVC-NEXT:     [[C:%.*]] = icmp eq ptr @fdef1, @flocal
; OTHER-NEXT:    ret i1 false
define i1 @fn_def_local() {
  %c = icmp eq ptr @fdef1, @flocal
  ret i1 %c
}

; CHECK-LABEL: @var_decl_decl(
; MSVC-NEXT:     [[C:%.*]] = icmp eq ptr @decl1, @decl2
; OTHER-NEXT:    ret i1 false
define i1 @var_decl_decl() {
  %c = icmp eq ptr @decl1, @decl2
  ret i1 %c
}

; CHECK-LABEL: @var_decl_def(
; MSVC-NEXT:     [[C:%.*]] = icmp eq ptr @decl1, @def1
; OTHER-NEXT:    ret i1 false
define i1 @var_decl_def() {
  %c = icmp eq ptr @decl1, @def1
  ret i1 %c
}

; Two definitions of variables, or one only this object can name, stay apart.
; CHECK-LABEL: @var_def_def(
; CHECK-NEXT:    ret i1 false
define i1 @var_def_def() {
  %c = icmp eq ptr @def1, @def2
  ret i1 %c
}

; CHECK-LABEL: @const_def_def(
; CHECK-NEXT:    ret i1 false
define i1 @const_def_def() {
  %c = icmp eq ptr @const1, @const2
  ret i1 %c
}

; CHECK-LABEL: @var_decl_local(
; CHECK-NEXT:    ret i1 false
define i1 @var_decl_local() {
  %c = icmp eq ptr @decl1, @local
  ret i1 %c
}

; CHECK-LABEL: @null(
; CHECK-NEXT:    ret i1 false
define i1 @null() {
  %c = icmp eq ptr @fdecl1, null
  ret i1 %c
}

; CHECK-LABEL: @self(
; CHECK-NEXT:    ret i1 true
define i1 @self() {
  %c = icmp eq ptr @fdecl1, @fdecl1
  ret i1 %c
}

; CHECK-LABEL: @stack(
; CHECK:         ret i1 false
define i1 @stack() {
  %a = alloca i32
  %c = icmp eq ptr %a, @decl1
  ret i1 %c
}
