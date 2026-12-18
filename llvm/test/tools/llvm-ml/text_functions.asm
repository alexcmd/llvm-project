; CATSTR, SUBSTR, SIZESTR, INSTR and the functions with their names.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

print macro a, b
  db "&a", 0, "&b", 0
endm
twice macro a
  exitm <a&&a>
endm

.data
name1 textequ <abcdef>
name2 textequ name1, <gh>
name3 catstr name2, <!>>, %5 + 6
print %name3, %name2
name4 substr name1, 3
name5 substr name1, 2, 3
print %name4, %name5
size1 sizestr name1
place instr name1, <cd>
place2 instr 4, <abcabc>, <a>
place3 instr 5, <abcabc>, <a>
db size1, place, place2, place3
size1 sizestr <>
db size1

name6 textequ @CatStr(<a>, %name1, twice(b), @SubStr(<xyz>, 2))
name7 textequ @SubStr(@CatStr(<ab>, <cd>), 2, 2)
print %name6, %name7
print %@CatStr(a b , <c, d>), x%name7
db @SizeStr(<abc>), @SizeStr(), @InStr(, <abc>, <c>), @InStr(2, abcabc, a)
; What follows a function in the line, and the next line.
db @CatStr(<5>, <6>), 1
db @CatStr(<5>, <+>, 6) + 1
db 7
ifidn @CatStr(<a>, <b>), <ab>
  db 8
endif
.radix 16
print @SizeStr(<abcdefghijkl>), %0ffh

.code
@CatStr(<r>, <et>)
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: c3 ret
; CHECK-DATA:      0000 61626364 65666768 3e313100 61626364 abcdefgh>11.abcd
; CHECK-DATA-NEXT: 0010 65666768 00636465 66006263 64000603 efgh.cdef.bcd...
; CHECK-DATA-NEXT: 0020 04000061 61626364 65666262 797a0062 ...aabcdefbbyz.b
; CHECK-DATA-NEXT: 0030 63006120 62632c20 64007862 63000300 c.a bc, d.xbc...
; CHECK-DATA-NEXT: 0040 03043801 0c070830 43004646 00 ..8....0C.FF.
