// REQUIRES: x86
// LNK4300 as link.exe 14.51.36260 (probed): an explicit /INCREMENTAL, given
// last, with a loaded object that has a .ASAN$GL section warns once, with or
// without /DEBUG, .exe and .dll alike, before LNK4302. The incremental mode
// /DEBUG implies, /INCREMENTAL:NO last, an option that drops /INCREMENTAL
// with LNK4075 (/OPT:REF, /OPT:ICF, /LTCG, /RELEASE), /ignore:4300, or the
// VCAsan marker alone: silent. /wx or /wx:4300: LNK1218, exit 4300.
// link.exe then restarts the link and prints the option warnings (LNK4044,
// LNK4315) again, in order; so does the incremental link /DEBUG implies,
// without LNK4300 (REPEAT below).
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
// WARN-NOT: LNK4075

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

// RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4300 -- lld-link -out:e.exe -entry:main -subsystem:console main.obj gl.obj marker.obj -incremental -wx \
// RUN:   | FileCheck --check-prefix=WX %s
// RUN: not ls e.exe
// RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4300 -- lld-link -out:e.exe -entry:main -subsystem:console main.obj gl.obj -incremental -wx:4300 \
// RUN:   | FileCheck --check-prefix=WX %s
// WX:      LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// WX-NEXT: LINK : error LNK1218: warning treated as error; no output file generated
// WX-NOT:  LNK4302

// RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4302 -- lld-link -out:f.exe -entry:main -subsystem:console main.obj gl.obj marker.obj -incremental -wx:4302 \
// RUN:   | FileCheck --check-prefix=WX4302 %s
// WX4302:      LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// WX4302-NEXT: LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting
// WX4302-NEXT: LINK : error LNK1218: warning treated as error; no output file generated

// Restart repeats (link.exe 14.51.36260, probed with cl /fsanitize=address
// objects): the option warnings again, after LNK4300 when it is printed,
// before the import library line.
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -foo -bar 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEAT %s
// REPEAT:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT-NEXT: LINK : warning LNK4044: unrecognized option '/bar'; ignored
// REPEAT-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT-NEXT: LINK : warning LNK4044: unrecognized option '/bar'; ignored
// REPEAT-NOT:  LNK

// Without /nologo the logo is repeated too (lit sets LINK=/nologo; cleared):
// logo, warnings, LNK4300, logo, warnings.
// RUN: env LINK= lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -foo -bar 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEATLOGO %s
// REPEATLOGO:      {{^}}lld-link openrt version {{.+}}{{$}}
// REPEATLOGO-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
// REPEATLOGO-EMPTY:
// REPEATLOGO-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATLOGO-NEXT: LINK : warning LNK4044: unrecognized option '/bar'; ignored
// REPEATLOGO-NEXT: {{^}}lld-link openrt version {{.+}}{{$}}
// REPEATLOGO-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
// REPEATLOGO-EMPTY:
// REPEATLOGO-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATLOGO-NEXT: LINK : warning LNK4044: unrecognized option '/bar'; ignored
// RUN: env LINK= lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -foo -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEATLOGO4300 %s
// REPEATLOGO4300:      {{^}}lld-link openrt version {{.+}}{{$}}
// REPEATLOGO4300:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATLOGO4300-NEXT: LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// REPEATLOGO4300-NEXT: {{^}}lld-link openrt version {{.+}}{{$}}
// REPEATLOGO4300-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
// REPEATLOGO4300-EMPTY:
// REPEATLOGO4300-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored

// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -foo -incremental 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEAT4300 %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -foo -incremental -debug:none 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEAT4300 %s
// REPEAT4300:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT4300-NEXT: LINK : warning LNK4300: ignoring '/INCREMENTAL' because input module contains ASAN metadata
// REPEAT4300-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT4300-NOT:  LNK

// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -foo -debug:fastlink 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEAT4315 %s
// REPEAT4315:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT4315-NEXT: LINK : warning LNK4315: /DEBUG:FASTLINK is no longer supported. Using /DEBUG:FULL instead.
// REPEAT4315-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEAT4315-NEXT: LINK : warning LNK4315: /DEBUG:FASTLINK is no longer supported. Using /DEBUG:FULL instead.

// RUN: lld-link -out:h.dll -dll -noentry gl.obj main.obj -export:main -debug -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=REPEATDLL %s
// REPEATDLL:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATDLL-NEXT: LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATDLL-NEXT: {{^}}   Creating library h.lib and object h.exp{{$}}

// No restart: no .ASAN$GL, or incremental linking off.
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj marker.obj -debug -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -opt:ref -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -opt:icf -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -release -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -ltcg -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -profile -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -incremental:no -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -foo 2>&1 \
// RUN:   | FileCheck --check-prefix=ONCE %s
// ONCE:     LINK : warning LNK4044: unrecognized option '/foo'; ignored
// ONCE-NOT: LNK4044

// Under /WX the first warning stops the link.
// RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link -out:g.exe -entry:main -subsystem:console main.obj gl.obj -debug -foo -wx \
// RUN:   | FileCheck --check-prefix=REPEATWX %s
// REPEATWX:      LINK : warning LNK4044: unrecognized option '/foo'; ignored
// REPEATWX-NEXT: LINK : error LNK1218: warning treated as error; no output file generated
// REPEATWX-NOT:  LNK4044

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
