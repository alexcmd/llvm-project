; ML.EXE and ML64.EXE pad code with their own NOP forms (ALIGN in a code
; segment). Values: ML64.EXE and ML.EXE 14.51.

; RUN: llvm-ml64 /nologo /c /ml64-encoding /Fo %t.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %t.obj | FileCheck %s --check-prefix=CHECK
; RUN: llvm-ml /nologo /c /ml64-encoding /DX32 /Fo %tx32.obj %s
; RUN: llvm-objdump -d -r --x86-asm-syntax=intel %tx32.obj | FileCheck %s --check-prefix=X32

ifdef X32
.686
.model flat
endif
.code
hlt
align 4
hlt
hlt
align 4
hlt
hlt
hlt
align 4
hlt
align 8
hlt
hlt
align 8
hlt
hlt
hlt
align 8
hlt
hlt
hlt
hlt
align 8
hlt
hlt
hlt
hlt
hlt
align 8
hlt
hlt
hlt
hlt
hlt
hlt
align 8
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 8
hlt
align 16
hlt
hlt
align 16
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
hlt
align 16
hlt
end

; CHECK:      0000000000000000 <.text$mn>:
; CHECK-NEXT: 0: f4 hlt
; CHECK-NEXT: 1: 0f 1f 00 nop dword ptr [rax]
; CHECK-NEXT: 4: f4 hlt
; CHECK-NEXT: 5: f4 hlt
; CHECK-NEXT: 6: 66 90 nop
; CHECK-NEXT: 8: f4 hlt
; CHECK-NEXT: 9: f4 hlt
; CHECK-NEXT: a: f4 hlt
; CHECK-NEXT: b: 90 nop
; CHECK-NEXT: c: f4 hlt
; CHECK-NEXT: d: 0f 1f 00 nop dword ptr [rax]
; CHECK-NEXT: 10: f4 hlt
; CHECK-NEXT: 11: f4 hlt
; CHECK-NEXT: 12: 66 0f 1f 44 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 18: f4 hlt
; CHECK-NEXT: 19: f4 hlt
; CHECK-NEXT: 1a: f4 hlt
; CHECK-NEXT: 1b: 0f 1f 44 00 00 nop dword ptr [rax + rax]
; CHECK-NEXT: 20: f4 hlt
; CHECK-NEXT: 21: f4 hlt
; CHECK-NEXT: 22: f4 hlt
; CHECK-NEXT: 23: f4 hlt
; CHECK-NEXT: 24: 0f 1f 40 00 nop dword ptr [rax]
; CHECK-NEXT: 28: f4 hlt
; CHECK-NEXT: 29: f4 hlt
; CHECK-NEXT: 2a: f4 hlt
; CHECK-NEXT: 2b: f4 hlt
; CHECK-NEXT: 2c: f4 hlt
; CHECK-NEXT: 2d: 0f 1f 00 nop dword ptr [rax]
; CHECK-NEXT: 30: f4 hlt
; CHECK-NEXT: 31: f4 hlt
; CHECK-NEXT: 32: f4 hlt
; CHECK-NEXT: 33: f4 hlt
; CHECK-NEXT: 34: f4 hlt
; CHECK-NEXT: 35: f4 hlt
; CHECK-NEXT: 36: 66 90 nop
; CHECK-NEXT: 38: f4 hlt
; CHECK-NEXT: 39: f4 hlt
; CHECK-NEXT: 3a: f4 hlt
; CHECK-NEXT: 3b: f4 hlt
; CHECK-NEXT: 3c: f4 hlt
; CHECK-NEXT: 3d: f4 hlt
; CHECK-NEXT: 3e: f4 hlt
; CHECK-NEXT: 3f: 90 nop
; CHECK-NEXT: 40: f4 hlt
; CHECK-NEXT: 41: 66 66 66 66 66 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 50: f4 hlt
; CHECK-NEXT: 51: f4 hlt
; CHECK-NEXT: 52: 66 66 66 66 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 60: f4 hlt
; CHECK-NEXT: 61: f4 hlt
; CHECK-NEXT: 62: f4 hlt
; CHECK-NEXT: 63: 66 66 66 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 70: f4 hlt
; CHECK-NEXT: 71: f4 hlt
; CHECK-NEXT: 72: f4 hlt
; CHECK-NEXT: 73: f4 hlt
; CHECK-NEXT: 74: 66 66 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 80: f4 hlt
; CHECK-NEXT: 81: f4 hlt
; CHECK-NEXT: 82: f4 hlt
; CHECK-NEXT: 83: f4 hlt
; CHECK-NEXT: 84: f4 hlt
; CHECK-NEXT: 85: 66 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: 90: f4 hlt
; CHECK-NEXT: 91: f4 hlt
; CHECK-NEXT: 92: f4 hlt
; CHECK-NEXT: 93: f4 hlt
; CHECK-NEXT: 94: f4 hlt
; CHECK-NEXT: 95: f4 hlt
; CHECK-NEXT: 96: 66 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: a0: f4 hlt
; CHECK-NEXT: a1: f4 hlt
; CHECK-NEXT: a2: f4 hlt
; CHECK-NEXT: a3: f4 hlt
; CHECK-NEXT: a4: f4 hlt
; CHECK-NEXT: a5: f4 hlt
; CHECK-NEXT: a6: f4 hlt
; CHECK-NEXT: a7: 66 0f 1f 84 00 00 00 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: b0: f4 hlt
; CHECK-NEXT: b1: f4 hlt
; CHECK-NEXT: b2: f4 hlt
; CHECK-NEXT: b3: f4 hlt
; CHECK-NEXT: b4: f4 hlt
; CHECK-NEXT: b5: f4 hlt
; CHECK-NEXT: b6: f4 hlt
; CHECK-NEXT: b7: f4 hlt
; CHECK-NEXT: b8: 0f 1f 84 00 00 00 00 00 nop dword ptr [rax + rax]
; CHECK-NEXT: c0: f4 hlt
; CHECK-NEXT: c1: f4 hlt
; CHECK-NEXT: c2: f4 hlt
; CHECK-NEXT: c3: f4 hlt
; CHECK-NEXT: c4: f4 hlt
; CHECK-NEXT: c5: f4 hlt
; CHECK-NEXT: c6: f4 hlt
; CHECK-NEXT: c7: f4 hlt
; CHECK-NEXT: c8: f4 hlt
; CHECK-NEXT: c9: 0f 1f 80 00 00 00 00 nop dword ptr [rax]
; CHECK-NEXT: d0: f4 hlt
; CHECK-NEXT: d1: f4 hlt
; CHECK-NEXT: d2: f4 hlt
; CHECK-NEXT: d3: f4 hlt
; CHECK-NEXT: d4: f4 hlt
; CHECK-NEXT: d5: f4 hlt
; CHECK-NEXT: d6: f4 hlt
; CHECK-NEXT: d7: f4 hlt
; CHECK-NEXT: d8: f4 hlt
; CHECK-NEXT: d9: f4 hlt
; CHECK-NEXT: da: 66 0f 1f 44 00 00 nop word ptr [rax + rax]
; CHECK-NEXT: e0: f4 hlt
; CHECK-NEXT: e1: f4 hlt
; CHECK-NEXT: e2: f4 hlt
; CHECK-NEXT: e3: f4 hlt
; CHECK-NEXT: e4: f4 hlt
; CHECK-NEXT: e5: f4 hlt
; CHECK-NEXT: e6: f4 hlt
; CHECK-NEXT: e7: f4 hlt
; CHECK-NEXT: e8: f4 hlt
; CHECK-NEXT: e9: f4 hlt
; CHECK-NEXT: ea: f4 hlt
; CHECK-NEXT: eb: 0f 1f 44 00 00 nop dword ptr [rax + rax]
; CHECK-NEXT: f0: f4 hlt
; CHECK-NEXT: f1: f4 hlt
; CHECK-NEXT: f2: f4 hlt
; CHECK-NEXT: f3: f4 hlt
; CHECK-NEXT: f4: f4 hlt
; CHECK-NEXT: f5: f4 hlt
; CHECK-NEXT: f6: f4 hlt
; CHECK-NEXT: f7: f4 hlt
; CHECK-NEXT: f8: f4 hlt
; CHECK-NEXT: f9: f4 hlt
; CHECK-NEXT: fa: f4 hlt
; CHECK-NEXT: fb: f4 hlt
; CHECK-NEXT: fc: 0f 1f 40 00 nop dword ptr [rax]
; CHECK-NEXT: 100: f4 hlt
; CHECK-NEXT: 101: f4 hlt
; CHECK-NEXT: 102: f4 hlt
; CHECK-NEXT: 103: f4 hlt
; CHECK-NEXT: 104: f4 hlt
; CHECK-NEXT: 105: f4 hlt
; CHECK-NEXT: 106: f4 hlt
; CHECK-NEXT: 107: f4 hlt
; CHECK-NEXT: 108: f4 hlt
; CHECK-NEXT: 109: f4 hlt
; CHECK-NEXT: 10a: f4 hlt
; CHECK-NEXT: 10b: f4 hlt
; CHECK-NEXT: 10c: f4 hlt
; CHECK-NEXT: 10d: 0f 1f 00 nop dword ptr [rax]
; CHECK-NEXT: 110: f4 hlt
; CHECK-NEXT: 111: f4 hlt
; CHECK-NEXT: 112: f4 hlt
; CHECK-NEXT: 113: f4 hlt
; CHECK-NEXT: 114: f4 hlt
; CHECK-NEXT: 115: f4 hlt
; CHECK-NEXT: 116: f4 hlt
; CHECK-NEXT: 117: f4 hlt
; CHECK-NEXT: 118: f4 hlt
; CHECK-NEXT: 119: f4 hlt
; CHECK-NEXT: 11a: f4 hlt
; CHECK-NEXT: 11b: f4 hlt
; CHECK-NEXT: 11c: f4 hlt
; CHECK-NEXT: 11d: f4 hlt
; CHECK-NEXT: 11e: 66 90 nop
; CHECK-NEXT: 120: f4 hlt
; CHECK-NEXT: 121: f4 hlt
; CHECK-NEXT: 122: f4 hlt
; CHECK-NEXT: 123: f4 hlt
; CHECK-NEXT: 124: f4 hlt
; CHECK-NEXT: 125: f4 hlt
; CHECK-NEXT: 126: f4 hlt
; CHECK-NEXT: 127: f4 hlt
; CHECK-NEXT: 128: f4 hlt
; CHECK-NEXT: 129: f4 hlt
; CHECK-NEXT: 12a: f4 hlt
; CHECK-NEXT: 12b: f4 hlt
; CHECK-NEXT: 12c: f4 hlt
; CHECK-NEXT: 12d: f4 hlt
; CHECK-NEXT: 12e: f4 hlt
; CHECK-NEXT: 12f: 90 nop
; CHECK-NEXT: 130: f4 hlt

; X32:      00000000 <.text$mn>:
; X32-NEXT: 0: f4 hlt
; X32-NEXT: 1: 8d 49 00 lea ecx, [ecx]
; X32-NEXT: 4: f4 hlt
; X32-NEXT: 5: f4 hlt
; X32-NEXT: 6: 8b ff mov edi, edi
; X32-NEXT: 8: f4 hlt
; X32-NEXT: 9: f4 hlt
; X32-NEXT: a: f4 hlt
; X32-NEXT: b: 90 nop
; X32-NEXT: c: f4 hlt
; X32-NEXT: d: 8d 49 00 lea ecx, [ecx]
; X32-NEXT: 10: f4 hlt
; X32-NEXT: 11: f4 hlt
; X32-NEXT: 12: 8d 9b 00 00 00 00 lea ebx, [ebx]
; X32-NEXT: 18: f4 hlt
; X32-NEXT: 19: f4 hlt
; X32-NEXT: 1a: f4 hlt
; X32-NEXT: 1b: eb 03 jmp 0x20 <.text$mn+0x20>
; X32-NEXT: 1d: cc int3
; X32-NEXT: 1e: cc int3
; X32-NEXT: 1f: cc int3
; X32-NEXT: 20: f4 hlt
; X32-NEXT: 21: f4 hlt
; X32-NEXT: 22: f4 hlt
; X32-NEXT: 23: f4 hlt
; X32-NEXT: 24: 8d 64 24 00 lea esp, [esp]
; X32-NEXT: 28: f4 hlt
; X32-NEXT: 29: f4 hlt
; X32-NEXT: 2a: f4 hlt
; X32-NEXT: 2b: f4 hlt
; X32-NEXT: 2c: f4 hlt
; X32-NEXT: 2d: 8d 49 00 lea ecx, [ecx]
; X32-NEXT: 30: f4 hlt
; X32-NEXT: 31: f4 hlt
; X32-NEXT: 32: f4 hlt
; X32-NEXT: 33: f4 hlt
; X32-NEXT: 34: f4 hlt
; X32-NEXT: 35: f4 hlt
; X32-NEXT: 36: 8b ff mov edi, edi
; X32-NEXT: 38: f4 hlt
; X32-NEXT: 39: f4 hlt
; X32-NEXT: 3a: f4 hlt
; X32-NEXT: 3b: f4 hlt
; X32-NEXT: 3c: f4 hlt
; X32-NEXT: 3d: f4 hlt
; X32-NEXT: 3e: f4 hlt
; X32-NEXT: 3f: 90 nop
; X32-NEXT: 40: f4 hlt
; X32-NEXT: 41: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 48: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 4f: 90 nop
; X32-NEXT: 50: f4 hlt
; X32-NEXT: 51: f4 hlt
; X32-NEXT: 52: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 59: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 60: f4 hlt
; X32-NEXT: 61: f4 hlt
; X32-NEXT: 62: f4 hlt
; X32-NEXT: 63: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 6a: 8d 9b 00 00 00 00 lea ebx, [ebx]
; X32-NEXT: 70: f4 hlt
; X32-NEXT: 71: f4 hlt
; X32-NEXT: 72: f4 hlt
; X32-NEXT: 73: f4 hlt
; X32-NEXT: 74: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 7b: eb 03 jmp 0x80 <.text$mn+0x80>
; X32-NEXT: 7d: cc int3
; X32-NEXT: 7e: cc int3
; X32-NEXT: 7f: cc int3
; X32-NEXT: 80: f4 hlt
; X32-NEXT: 81: f4 hlt
; X32-NEXT: 82: f4 hlt
; X32-NEXT: 83: f4 hlt
; X32-NEXT: 84: f4 hlt
; X32-NEXT: 85: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 8c: 8d 64 24 00 lea esp, [esp]
; X32-NEXT: 90: f4 hlt
; X32-NEXT: 91: f4 hlt
; X32-NEXT: 92: f4 hlt
; X32-NEXT: 93: f4 hlt
; X32-NEXT: 94: f4 hlt
; X32-NEXT: 95: f4 hlt
; X32-NEXT: 96: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: 9d: 8d 49 00 lea ecx, [ecx]
; X32-NEXT: a0: f4 hlt
; X32-NEXT: a1: f4 hlt
; X32-NEXT: a2: f4 hlt
; X32-NEXT: a3: f4 hlt
; X32-NEXT: a4: f4 hlt
; X32-NEXT: a5: f4 hlt
; X32-NEXT: a6: f4 hlt
; X32-NEXT: a7: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: ae: 8b ff mov edi, edi
; X32-NEXT: b0: f4 hlt
; X32-NEXT: b1: f4 hlt
; X32-NEXT: b2: f4 hlt
; X32-NEXT: b3: f4 hlt
; X32-NEXT: b4: f4 hlt
; X32-NEXT: b5: f4 hlt
; X32-NEXT: b6: f4 hlt
; X32-NEXT: b7: f4 hlt
; X32-NEXT: b8: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: bf: 90 nop
; X32-NEXT: c0: f4 hlt
; X32-NEXT: c1: f4 hlt
; X32-NEXT: c2: f4 hlt
; X32-NEXT: c3: f4 hlt
; X32-NEXT: c4: f4 hlt
; X32-NEXT: c5: f4 hlt
; X32-NEXT: c6: f4 hlt
; X32-NEXT: c7: f4 hlt
; X32-NEXT: c8: f4 hlt
; X32-NEXT: c9: 8d a4 24 00 00 00 00 lea esp, [esp]
; X32-NEXT: d0: f4 hlt
; X32-NEXT: d1: f4 hlt
; X32-NEXT: d2: f4 hlt
; X32-NEXT: d3: f4 hlt
; X32-NEXT: d4: f4 hlt
; X32-NEXT: d5: f4 hlt
; X32-NEXT: d6: f4 hlt
; X32-NEXT: d7: f4 hlt
; X32-NEXT: d8: f4 hlt
; X32-NEXT: d9: f4 hlt
; X32-NEXT: da: 8d 9b 00 00 00 00 lea ebx, [ebx]
; X32-NEXT: e0: f4 hlt
; X32-NEXT: e1: f4 hlt
; X32-NEXT: e2: f4 hlt
; X32-NEXT: e3: f4 hlt
; X32-NEXT: e4: f4 hlt
; X32-NEXT: e5: f4 hlt
; X32-NEXT: e6: f4 hlt
; X32-NEXT: e7: f4 hlt
; X32-NEXT: e8: f4 hlt
; X32-NEXT: e9: f4 hlt
; X32-NEXT: ea: f4 hlt
; X32-NEXT: eb: eb 03 jmp 0xf0 <.text$mn+0xf0>
; X32-NEXT: ed: cc int3
; X32-NEXT: ee: cc int3
; X32-NEXT: ef: cc int3
; X32-NEXT: f0: f4 hlt
; X32-NEXT: f1: f4 hlt
; X32-NEXT: f2: f4 hlt
; X32-NEXT: f3: f4 hlt
; X32-NEXT: f4: f4 hlt
; X32-NEXT: f5: f4 hlt
; X32-NEXT: f6: f4 hlt
; X32-NEXT: f7: f4 hlt
; X32-NEXT: f8: f4 hlt
; X32-NEXT: f9: f4 hlt
; X32-NEXT: fa: f4 hlt
; X32-NEXT: fb: f4 hlt
; X32-NEXT: fc: 8d 64 24 00 lea esp, [esp]
; X32-NEXT: 100: f4 hlt
; X32-NEXT: 101: f4 hlt
; X32-NEXT: 102: f4 hlt
; X32-NEXT: 103: f4 hlt
; X32-NEXT: 104: f4 hlt
; X32-NEXT: 105: f4 hlt
; X32-NEXT: 106: f4 hlt
; X32-NEXT: 107: f4 hlt
; X32-NEXT: 108: f4 hlt
; X32-NEXT: 109: f4 hlt
; X32-NEXT: 10a: f4 hlt
; X32-NEXT: 10b: f4 hlt
; X32-NEXT: 10c: f4 hlt
; X32-NEXT: 10d: 8d 49 00 lea ecx, [ecx]
; X32-NEXT: 110: f4 hlt
; X32-NEXT: 111: f4 hlt
; X32-NEXT: 112: f4 hlt
; X32-NEXT: 113: f4 hlt
; X32-NEXT: 114: f4 hlt
; X32-NEXT: 115: f4 hlt
; X32-NEXT: 116: f4 hlt
; X32-NEXT: 117: f4 hlt
; X32-NEXT: 118: f4 hlt
; X32-NEXT: 119: f4 hlt
; X32-NEXT: 11a: f4 hlt
; X32-NEXT: 11b: f4 hlt
; X32-NEXT: 11c: f4 hlt
; X32-NEXT: 11d: f4 hlt
; X32-NEXT: 11e: 8b ff mov edi, edi
; X32-NEXT: 120: f4 hlt
; X32-NEXT: 121: f4 hlt
; X32-NEXT: 122: f4 hlt
; X32-NEXT: 123: f4 hlt
; X32-NEXT: 124: f4 hlt
; X32-NEXT: 125: f4 hlt
; X32-NEXT: 126: f4 hlt
; X32-NEXT: 127: f4 hlt
; X32-NEXT: 128: f4 hlt
; X32-NEXT: 129: f4 hlt
; X32-NEXT: 12a: f4 hlt
; X32-NEXT: 12b: f4 hlt
; X32-NEXT: 12c: f4 hlt
; X32-NEXT: 12d: f4 hlt
; X32-NEXT: 12e: f4 hlt
; X32-NEXT: 12f: 90 nop
; X32-NEXT: 130: f4 hlt
