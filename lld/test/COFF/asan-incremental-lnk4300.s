// REQUIRES: x86
// LNK4300 as link.exe 14.51.36260 (probed): an explicit /INCREMENTAL, given
// last, with a loaded object that has a .ASAN$GL section warns once, with or
// without /DEBUG, .exe and .dll alike, before LNK4302. The incremental mode
// /DEBUG implies, /INCREMENTAL:NO last, an option that drops /INCREMENTAL
// with LNK4075 (/OPT:REF, /OPT:ICF, /LTCG, /RELEASE), /ignore:4300, or the
// VCAsan marker alone: silent. /WX or /WX:4300: LNK1218, exit 4300.
// RUN: split-file %s %t.dir && cd %t.dir
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc gl.s -o gl.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc marker.s -o marker.obj

// RUN: lld-link -out:a.exe -entry:main -subsystem:console main.obj gl.obj -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:a.exe -entry:main -subsystem:console main.obj gl.obj -incremental -debug 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:a.exe -entry:main -subsystem:console main.obj gl.obj -incremental:no -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:b.dll -dll -noentry gl.obj -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// WARN:     LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// WARN-NOT: LNK4300
// WARN-NOT: ignoring '/incremental'

// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -debug 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -incremental -incremental:no 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -incremental -opt:ref 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -incremental -opt:icf 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -incremental -release 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj gl.obj -incremental -ignore:4300 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj marker.obj -incremental -debug 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// NOWARN-NOT: LNK4300

// Without /DEBUG and with the VCAsan marker: LNK4300, then LNK4302.
// RUN: lld-link -out:d.exe -entry:main -subsystem:console main.obj gl.obj marker.obj -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=ORDER %s
// ORDER:      LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// ORDER-NEXT: LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting

// RUN: %python %p/Inputs/exit-code.py 4300 -- lld-link -out:e.exe -entry:main -subsystem:console main.obj gl.obj marker.obj -incremental -wx \
// RUN:   | FileCheck --check-prefix=WX %s
// RUN: not ls e.exe
// RUN: %python %p/Inputs/exit-code.py 4300 -- lld-link -out:e.exe -entry:main -subsystem:console main.obj gl.obj -incremental -wx:4300 \
// RUN:   | FileCheck --check-prefix=WX %s
// WX:      LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// WX-NEXT: LINK : error LNK1218: warning treated as error; no output file generated
// WX-NOT:  LNK4302

// RUN: %python %p/Inputs/exit-code.py 4302 -- lld-link -out:f.exe -entry:main -subsystem:console main.obj gl.obj marker.obj -incremental -wx:4302 \
// RUN:   | FileCheck --check-prefix=WX4302 %s
// WX4302:      LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// WX4302-NEXT: LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting
// WX4302-NEXT: LINK : error LNK1218: warning treated as error; no output file generated

//--- main.s
.text
.globl main
main:
  ret

//--- gl.s
.section ".ASAN$GL","dr"
.quad 0

//--- marker.s
.data
.globl __you_must_link_with_VCAsan_lib
__you_must_link_with_VCAsan_lib:
.long 1
