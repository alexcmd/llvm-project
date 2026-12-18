; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s

.code

foo PROC
  ret
foo ENDP

bar PROC
  ret
bar ENDP

t1:
alias foo = bar
alias foo = <bar>
alias <foo> = bar

; CHECK: error: A2051:text item required
; CHECK: error: A2051:text item required
; CHECK: error: A2051:text item required

t2:
alias <foo> <bar>
alias <foo>, <bar>

; CHECK: error: A2008:syntax error : in directive
; CHECK: error: A2008:syntax error : ,

t3:
alias <foo = bar>
alias <foo = bar

; CHECK: error: A2008:syntax error : in directive
; CHECK: error: A2045:missing angle bracket or brace in literal

END