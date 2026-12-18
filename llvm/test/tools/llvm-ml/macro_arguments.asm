; The arguments of a macro are texts.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-objdump -s -j .data %t.obj | FileCheck %s --check-prefix=CHECK-DATA

print macro a, b:=<none>
  db "&a", 0, "&b", 0
endm
all macro first, rest:vararg
  db "&first", 0, "&rest", 0
endm
load macro register, address
  mov register, address
endm
value macro a, b
  exitm <a b>
endm

.data
text textequ <x y>
number = 3

; Blanks and the names of texts stay; <> goes, '!' escapes, %...
print a b, c
print  a , b  ; comment
print <a, b>, <<c> d>
print a!, b, !<c
print (a, b)
print text, %text
print a%text, x%number
print %number * 2 + 1, %-number
print %number
print a, b
print 'a, b', [a + b]
print a \ ; comment
  b, c
print value(1, 2) 3, value(<4, 5>)
all 1, 2 , 3
all 1, <2, 3>, 4 5, %5 + 1
all 1, , 2

for x, <a, b c, <d, e>, %number, text>
  db "&x", 0
endm
for x, <>
  db 1
endm
forc x, <a!>b>
  db "&x"
endm

print macro a ; A new definition.
  db "&a"
endm
print z

.code
load eax, dword ptr [rbx + 4]
load al, byte ptr [rbx] + 1
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: 8b 43 04 mov eax, dword ptr [rbx + 0x4]
; CHECK-NEXT: 3: 8a 43 01 mov al, byte ptr [rbx + 0x1]
; CHECK-DATA:      0000 61206200 63006100 6200612c 2062003c a b.c.a.b.a, b.<
; CHECK-DATA-NEXT: 0010 633e2064 00612c20 62003c63 00286100 c> d.a, b.<c.(a.
; CHECK-DATA-NEXT: 0020 62290074 65787400 78207900 61782079 b).text.x y.ax y
; CHECK-DATA-NEXT: 0030 00783300 37002d33 0033006e 6f6e6500 .x3.7.-3.3.none.
; CHECK-DATA-NEXT: 0040 61006200 27612c20 6227005b 61202b20 a.b.'a, b'.[a +
; CHECK-DATA-NEXT: 0050 625d0061 20620063 00312032 20330034 b].a b.c.1 2 3.4
; CHECK-DATA-NEXT: 0060 2c203520 00310032 2c330031 00322c20 , 5 .1.2,3.1.2,
; CHECK-DATA-NEXT: 0070 332c3420 352c3600 31002c32 00610062 3,4 5,6.1.,2.a.b
; CHECK-DATA-NEXT: 0080 20630064 2c206500 33007465 78740061 c.d, e.3.text.a
; CHECK-DATA-NEXT: 0090 3e627a >bz
