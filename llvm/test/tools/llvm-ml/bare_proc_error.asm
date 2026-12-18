; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s

; CHECK: :[[# @LINE+1]]:1: error: A2034:must be in segment block
foo PROC
; CHECK: :[[# @LINE+1]]:6: error: A2034:must be in segment block
  ret
foo ENDP
