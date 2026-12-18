; 32-bit: the language types, the names they give, callee cleanup, FAR.
; Values: ML.EXE 14.51.

; RUN: llvm-ml /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s
; RUN: llvm-readobj --symbols %t.obj | FileCheck %s --check-prefix=SYM

.686
.model flat, stdcall

PUBLIC std2, vis
EXTERN ext:dword, c extc:dword, stdcall exts:near

.data
PUBLIC datum
datum dword 1

.code
std2 PROC a1:byte, a2:qword
 LOCAL x:word
 mov al, a1
 mov x, ax
 mov eax, ext
 add eax, extc
 call exts
 call cdecl1
 ret
std2 ENDP

cdecl1 PROC C USES ebx esi, a1:dword, a2:VARARG
 mov eax, a1
 lea ecx, a2
 ret
cdecl1 ENDP

pas PROC pascal a1:dword, a2:dword
 mov eax, a1
 ret
pas ENDP

sys PROC syscall PRIVATE a1:dword
 mov eax, a1
 ret
sys ENDP

vis PROC NEAR PUBLIC a1:dword, a2:dword
 mov eax, a2
 ret 4
vis ENDP

fary PROC FAR C a1:dword
 mov eax, a1
 ret
fary ENDP

faru PROC FAR USES ds
 ret
faru ENDP

OPTION LANGUAGE:C
OPTION PROC:PRIVATE
hidden PROC a1:dword
 retn
hidden ENDP
forced PROC PUBLIC <FORCEFRAME>
 ret
forced ENDP
END

; CHECK:      00000000 <_std2@12>:
; CHECK-NEXT: 0: 55 push ebp
; CHECK-NEXT: 1: 8b ec mov ebp, esp
; CHECK-NEXT: 3: 83 c4 fc add esp, -0x4
; CHECK-NEXT: 6: 8a 45 08 mov al, byte ptr [ebp + 0x8]
; CHECK-NEXT: 9: 66 89 45 fe mov word ptr [ebp - 0x2], ax
; CHECK-NEXT: d: a1 00 00 00 00 mov eax, dword ptr [0x0]
; CHECK-NEXT: 0000000e: IMAGE_REL_I386_DIR32 _ext
; CHECK-NEXT: 12: 03 05 00 00 00 00 add eax, dword ptr [0x0]
; CHECK-NEXT: 00000014: IMAGE_REL_I386_DIR32 _extc
; CHECK-NEXT: 18: e8 00 00 00 00 call 0x1d <_std2@12+0x1d>
; CHECK-NEXT: 00000019: IMAGE_REL_I386_REL32 _exts
; CHECK-NEXT: 1d: e8 04 00 00 00 call 0x26 <_cdecl1>
; CHECK-NEXT: 22: c9 leave
; CHECK-NEXT: 23: c2 0c 00 ret 0xc
; CHECK:      00000026 <_cdecl1>:
; CHECK-NEXT: 26: 55 push ebp
; CHECK-NEXT: 27: 8b ec mov ebp, esp
; CHECK-NEXT: 29: 53 push ebx
; CHECK-NEXT: 2a: 56 push esi
; CHECK-NEXT: 2b: 8b 45 08 mov eax, dword ptr [ebp + 0x8]
; CHECK-NEXT: 2e: 8d 4d 0c lea ecx, [ebp + 0xc]
; CHECK-NEXT: 31: 5e pop esi
; CHECK-NEXT: 32: 5b pop ebx
; CHECK-NEXT: 33: c9 leave
; CHECK-NEXT: 34: c3 ret
; CHECK:      00000035 <PAS>:
; CHECK-NEXT: 35: 55 push ebp
; CHECK-NEXT: 36: 8b ec mov ebp, esp
; CHECK-NEXT: 38: 8b 45 0c mov eax, dword ptr [ebp + 0xc]
; CHECK-NEXT: 3b: c9 leave
; CHECK-NEXT: 3c: c2 08 00 ret 0x8
; CHECK:      0000003f <sys>:
; CHECK-NEXT: 3f: 55 push ebp
; CHECK-NEXT: 40: 8b ec mov ebp, esp
; CHECK-NEXT: 42: 8b 45 08 mov eax, dword ptr [ebp + 0x8]
; CHECK-NEXT: 45: c9 leave
; CHECK-NEXT: 46: c3 ret
; CHECK:      00000047 <_vis@8>:
; CHECK-NEXT: 47: 55 push ebp
; CHECK-NEXT: 48: 8b ec mov ebp, esp
; CHECK-NEXT: 4a: 8b 45 0c mov eax, dword ptr [ebp + 0xc]
; CHECK-NEXT: 4d: c9 leave
; CHECK-NEXT: 4e: c2 04 00 ret 0x4
; CHECK:      00000051 <_fary>:
; CHECK-NEXT: 51: 55 push ebp
; CHECK-NEXT: 52: 8b ec mov ebp, esp
; CHECK-NEXT: 54: 8b 45 0c mov eax, dword ptr [ebp + 0xc]
; CHECK-NEXT: 57: c9 leave
; CHECK-NEXT: 58: cb retf
; CHECK:      00000059 <_faru@0>:
; CHECK-NEXT: 59: 1e push ds
; CHECK-NEXT: 5a: 1f pop ds
; CHECK-NEXT: 5b: cb retf
; CHECK:      0000005c <_hidden>:
; CHECK-NEXT: 5c: 55 push ebp
; CHECK-NEXT: 5d: 8b ec mov ebp, esp
; CHECK-NEXT: 5f: c3 ret
; CHECK:      00000060 <_forced>:
; CHECK-NEXT: 60: 55 push ebp
; CHECK-NEXT: 61: 8b ec mov ebp, esp
; CHECK-NEXT: 63: c9 leave
; CHECK-NEXT: 64: c3 ret

; SYM:      Name: _std2@12
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: _vis@8
; SYM-NEXT: Value: 71
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: _ext
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: IMAGE_SYM_UNDEFINED
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: External
; SYM:      Name: _extc
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: IMAGE_SYM_UNDEFINED
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: External
; SYM:      Name: _exts
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: IMAGE_SYM_UNDEFINED
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: External
; SYM:      Name: _datum
; SYM-NEXT: Value: 0
; SYM-NEXT: Section: .data
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Null
; SYM-NEXT: StorageClass: External
; SYM:      Name: _cdecl1
; SYM-NEXT: Value: 38
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: PAS
; SYM-NEXT: Value: 53
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: sys
; SYM-NEXT: Value: 63
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: Static
; SYM:      Name: _fary
; SYM-NEXT: Value: 81
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: _faru@0
; SYM-NEXT: Value: 89
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
; SYM:      Name: _hidden
; SYM-NEXT: Value: 92
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: Static
; SYM:      Name: _forced
; SYM-NEXT: Value: 96
; SYM-NEXT: Section: .text$mn
; SYM-NEXT: BaseType: Null
; SYM-NEXT: ComplexType: Function
; SYM-NEXT: StorageClass: External
