; RUN: not llvm-ml -filetype=s %s /Fo /dev/null 2>&1 | FileCheck %s --implicit-check-not=error:

; CHECK: :[[# @LINE + 1]]:8: error: A2008:syntax error : integer
extern 123

; CHECK: :[[# @LINE + 1]]:14: error: A2195:parameter or local cannot have void type : foo0
extern foo0 :

; CHECK: :[[# @LINE + 1]]:15: error: A2006:undefined symbol : typedoesnotexist
extern bar0 : typedoesnotexist

extern foo1 : dword, bar1 : word

.code

; CHECK: :[[# @LINE + 1]]:1: error: A2022:instruction operands must be the same size
mov bx, foo1

; CHECK: :[[# @LINE + 1]]:1: error: A2022:instruction operands must be the same size
mov bl, bar1

END
