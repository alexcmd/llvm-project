; ML64.EXE: an unwind directive outside a procedure is ignored (warning
; A4020); in a procedure without FRAME it is error A2221. As ML64.EXE 14.51
; reports (it also warns A4026, which is not modelled).

; RUN: not llvm-ml64 /nologo /c /Fo /dev/null %s 2>&1 | FileCheck %s --implicit-check-not=error: --implicit-check-not=warning:

.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: warning: A4020:directive ignored outside a procedure
 .endprolog
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: warning: A4020:directive ignored outside a procedure
 .allocstack 8
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: warning: A4020:directive ignored outside a procedure
 .pushreg rbx
f proc
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2221:Missing Frame in proc, no unwind code will be generated.
 .endprolog
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2221:Missing Frame in proc, no unwind code will be generated.
 .allocstack 8
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2221:Missing Frame in proc, no unwind code will be generated.
 .pushreg rbx
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2221:Missing Frame in proc, no unwind code will be generated.
 .setframe rbp, 0
 ret
f endp
end
