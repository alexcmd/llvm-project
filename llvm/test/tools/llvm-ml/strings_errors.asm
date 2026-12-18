; RUN: not llvm-ml64 -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

.code

oversize_string_test PROC

  mov rax, "abcdefghi"
  mov rax, 'abcdefghi'
; CHECK: error: A2084:constant value too large
; CHECK: error: A2084:constant value too large

  ret
oversize_string_test ENDP

end
