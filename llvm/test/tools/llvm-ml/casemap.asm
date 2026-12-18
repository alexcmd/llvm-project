; OPTION CASEMAP and names that differ in case only. NOTPUBLIC (the default):
; a name stands for the symbol of any spelling; the symbol has the spelling of
; its definition or EXTERN. NONE: the spelling is the name. ALL (ML.EXE only):
; as NOTPUBLIC, and the names are in upper case. As ML.EXE 14.51 and ML64.EXE
; 14.51 write them.

; RUN: llvm-ml64 /nologo /c /Fo %t64.obj %s
; RUN: llvm-readobj --symbols %t64.obj | FileCheck %s --check-prefix=X64
; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t64e.obj %s
; RUN: llvm-objdump -d -r %t64e.obj | FileCheck %s --check-prefix=DIS64
; RUN: llvm-ml /nologo /c /Fo %t32.obj %s
; RUN: llvm-readobj --symbols %t32.obj | FileCheck %s --check-prefix=X86

ifdef rax
.code
f0 proc
 call foo
 ret
f0 endp
Foo proc
 ret
Foo endp
public bar
Bar proc
 ret
Bar endp
extern ext1:proc
 call EXT1
 mov eax, Dv
option casemap:none
Fx proc
 ret
Fx endp
fx proc
 ret
fx endp
option casemap:notpublic
.data
dV dd 1
else
.686p
.model flat, c
option casemap:all
.code
foo proc
 ret
foo endp
option casemap:notpublic
Bar proc
 call FOO
 ret
Bar endp
extern Ex:near
 call ex
option casemap:none, casemap:notpublic
endif
end

; X64-DAG: Name: ext1{{$}}
; X64-DAG: Name: dV{{$}}
; X64-DAG: Name: f0{{$}}
; X64-DAG: Name: Foo{{$}}
; X64-DAG: Name: Bar{{$}}
; X64-DAG: Name: Fx{{$}}
; X64-DAG: Name: fx{{$}}

; DIS64:      0: e8 01 00 00 00 callq 0x6 <Foo>
; DIS64:      8: e8 00 00 00 00 callq
; DIS64-NEXT: IMAGE_REL_AMD64_REL32 ext1
; DIS64-NEXT: d: 8b 05 00 00 00 00 movl
; DIS64-NEXT: IMAGE_REL_AMD64_REL32 dV

; X86-DAG: Name: _FOO{{$}}
; X86-DAG: Name: _Bar{{$}}
; X86-DAG: Name: _Ex{{$}}
