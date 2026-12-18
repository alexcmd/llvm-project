; Errors that ML64.EXE 14.51 reports in its first pass, with its numbers and
; texts.

; RUN: not llvm-ml64 /nologo /c %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

extern f1:abs
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2004:symbol type conflict : f1
extern f1:dword
extern e2:dword
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2026:constant expected
k = f1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : fwd
if fwd
endif
fwd equ 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
w1 equ 123456789012345678901234h
S1 struct
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
  f1 oword 123456789012345678901234h
S1 ends
T10 typedef tbyte
T16 typedef oword
TX typedef xmmword
.data
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2006:undefined symbol : fwd2
db fwd2 dup (0)
fwd2 equ 2
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2005:symbol redefinition : e2
e2 dd 0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2172:too few bits in RECORD : ra
R1 record ra:0
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2089:too many bits in RECORD : rb
R2 record rb:65
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
T10 -5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
T16 -5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2016:expression expected
TX -5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size
oword 1208925819614629174706176
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2071:initializer magnitude too large for specified size
df 4294967298+1
.code
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pushd
pushd 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : pushq
pushq 5
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : retn
retn
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed
rep ret
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2068:instruction prefix not allowed
lock nop
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2024:invalid operand size for instruction
call dword ptr [rbx]
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2084:constant value too large
and eax, not 80000000h
and eax, not 1
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2189:invalid combination with segment alignment : 32
align 32
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A2008:syntax error : near
g proc near
; CHECK: :[[# @LINE + 1]]:{{[0-9]+}}: error: A1010:unmatched block nesting : g
g endp
end
