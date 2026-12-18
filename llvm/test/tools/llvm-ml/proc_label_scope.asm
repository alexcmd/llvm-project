; 'name:' is local to its procedure, 'name::' and LABEL are not.
; Values: ML64.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel %t.obj | FileCheck %s

.code
f PROC
 jmp done
 nop
done:
 jz done
 ret
f ENDP
g PROC
 nop
 jmp done
 nop
done:
 jmp shared
 ret
g ENDP
before LABEL near
h PROC
shared::
 nop
 jmp before
h ENDP
done:
 jmp done
 jmp last
; The reference above is not to this one.
i PROC
 nop
last:
 jmp last
i ENDP
last:
 nop

END

; CHECK:      <f>:
; CHECK-NEXT: 0: jmp 0x3 <f+0x3>
; CHECK-NEXT: 2: nop
; CHECK-NEXT: 3: je 0x3 <f+0x3>
; CHECK-NEXT: 5: ret
; CHECK:      <g>:
; CHECK-NEXT: 6: nop
; CHECK-NEXT: 7: jmp 0xa <g+0x4>
; CHECK-NEXT: 9: nop
; CHECK-NEXT: a: jmp 0xd <h>
; CHECK-NEXT: c: ret
; CHECK:      <h>:
; CHECK-NEXT: d: nop
; CHECK-NEXT: e: jmp 0xd <h>
; CHECK-NEXT: 10: jmp 0x10 <h+0x3>
; CHECK-NEXT: 12: jmp 0x17 <i+0x3>
; CHECK:      <i>:
; CHECK-NEXT: 14: nop
; CHECK-NEXT: 15: jmp 0x15 <i+0x1>
; CHECK-NEXT: 17: nop
