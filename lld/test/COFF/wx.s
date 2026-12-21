# REQUIRES: x86
# /WX, /WX:NO and /WX:nnnn[,nnnn] as link.exe 14.51 (probed): a warning made an
# error prints as a warning, then "LNK1218: warning treated as error; no
# output file generated", and the link stops with the warning's number as exit
# code. The last of /WX, /WX:NO, /WX:nnnn sets the mode; the numbers of every
# /WX:nnnn add up (/WX:NO keeps them). A bad number is LNK1147, exit 1147.
# The values of /WX:nnnn and /IGNORE:nnnn are checked first, in command-line
# order; LNK1146/LNK1147 there come after a banner line and an empty line,
# also under /nologo (link.exe prints its two-line banner there; lld-link its
# own identity line).

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o main.obj main.s
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o imp.obj imp.s

## /WX: the first warning stops the link; nothing is written.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:a.exe /entry:main -notarealopt=ion /nosuchopt /WX main.obj \
# RUN:   | FileCheck --check-prefix=ERROR %s
# RUN: not ls a.exe
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:a.exe /entry:main -notarealopt=ion /WX:NO /WX main.obj \
# RUN:   | FileCheck --check-prefix=ERROR %s
# ERROR:      LINK : warning LNK4044: unrecognized option '/notarealopt=ion'; ignored
# ERROR-NEXT: LINK : error LNK1218: warning treated as error; no output file generated
# ERROR-NOT:  {{.}}

# RUN: lld-link /out:b.exe /entry:main -notarealopt=ion /WX /WX:NO main.obj 2>&1 | \
# RUN:   FileCheck --check-prefix=WARNING %s
# WARNING:     LINK : warning LNK4044: unrecognized option '/notarealopt=ion'; ignored
# WARNING-NOT: LNK1218

## /WX:nnnn: only the named warnings.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:c.exe /entry:main /WX:4044 /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=LIST %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:c.exe /entry:main /wx:4217,4044 /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=LIST %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:c.exe /entry:main /WX:4044 /WX:NO /WX:4217 /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=LIST %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4044 -- lld-link /out:c.exe /entry:main /WX:NO /WX:4044 /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=LIST %s
# LIST:      LINK : warning LNK4044: unrecognized option '/nosuchopt'; ignored
# LIST-NEXT: LINK : error LNK1218: warning treated as error; no output file generated

# RUN: lld-link /out:d.exe /entry:main /WX:4217 /nosuchopt main.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=WARNING2 %s
# RUN: lld-link /out:d.exe /entry:main /WX /WX:4217 /nosuchopt main.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=WARNING2 %s
# RUN: lld-link /out:d.exe /entry:main /WX:4044 /WX:NO /nosuchopt main.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=WARNING2 %s
# WARNING2:     LINK : warning LNK4044: unrecognized option '/nosuchopt'; ignored
# WARNING2-NOT: LNK1218

## LNK4217 takes part with its number; lld's own warnings without a number
## only under /WX, with exit code 1218.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4217 -- lld-link /out:e.exe /entry:main /WX imp.obj \
# RUN:   | FileCheck --check-prefix=TAGGED %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 4217 -- lld-link /out:e.exe /entry:main /WX:4217 imp.obj \
# RUN:   | FileCheck --check-prefix=TAGGED %s
# TAGGED:      LINK : warning LNK4217: symbol 'f' defined in 'imp.obj' is imported by 'imp.obj'
# TAGGED:      LINK : error LNK1218: warning treated as error; no output file generated
# RUN: lld-link /out:f.exe /entry:main /WX:4044 imp.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=TAGGED-WARN %s
# TAGGED-WARN:     LINK : warning LNK4217: symbol 'f' defined in 'imp.obj' is imported by 'imp.obj'
# TAGGED-WARN-NOT: LNK1218
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1218 -- lld-link /out:g.exe /entry:main /WX --notarealopt main.obj \
# RUN:   | FileCheck --check-prefix=UNTAGGED %s
# UNTAGGED:      warning: ignoring unknown argument '--notarealopt'
# UNTAGGED-NEXT: LINK : error LNK1218: warning treated as error; no output file generated

## A bad number: LNK1147, before any other diagnostic. ',' is the only
## separator and an empty item is bad.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main "/WX:4217;4044" /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=BAD "-DOPT=/WX:4217;4044" %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:4044, /nosuchopt main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:4044, %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:4044,,4075 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:4044,,4075 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /nologo /out:h.exe /entry:main /WX:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out: /entry:main /WX:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /IGNORE:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/IGNORE:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /ignore:5000 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/ignore:5000 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /ignore:1 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/ignore:1 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /ignore:4044, main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/ignore:4044, %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /foo /IGNORE:abc /WX:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/IGNORE:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:abc /IGNORE:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /nosuchopt /WX:abc main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:abc %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:5000 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:5000 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:3999 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:3999 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:04044 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:04044 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /wx:4044x main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/wx:4044x %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:4044,LNK4217 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:4044,LNK4217 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /WX:NO:4044 main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/WX:NO:4044 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /ignore:longsections main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/ignore:longsections %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1147 -- lld-link /out:h.exe /entry:main /IGNORE:importeddllmain main.obj \
# RUN:   | FileCheck --check-prefix=BAD -DOPT=/IGNORE:importeddllmain %s
# BAD:      {{^}}lld-link openrt version {{.+}}{{$}}
# BAD-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
# BAD-EMPTY:
# BAD-NEXT: {{^}}LINK : fatal error LNK1147: invalid number specified with option '[[OPT]]'{{$}}
# BAD-NOT:  LNK

# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1146 -- lld-link /out:h.exe /entry:main /WX: main.obj \
# RUN:   | FileCheck --check-prefix=EMPTY -DOPT=/WX: %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1146 -- lld-link /out:h.exe /entry:main /WX:,4044 main.obj \
# RUN:   | FileCheck --check-prefix=EMPTY -DOPT=/WX:,4044 %s
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1146 -- lld-link /out:h.exe /entry:main /IGNORE: main.obj \
# RUN:   | FileCheck --check-prefix=EMPTY -DOPT=/IGNORE: %s
# EMPTY:      {{^}}lld-link openrt version {{.+}}{{$}}
# EMPTY-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
# EMPTY-EMPTY:
# EMPTY-NEXT: {{^}}LINK : fatal error LNK1146: no argument specified with option '[[OPT]]'{{$}}

## Other option errors have no banner.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1146 -- lld-link /out:h.exe /entry:main /foo: main.obj \
# RUN:   | FileCheck --check-prefix=NOBANNER %s
# NOBANNER-NOT: openrt
# NOBANNER:     LINK : fatal error LNK1146: no argument specified with option '/foo:'

## /IGNORE:nnnn[,nnnn] with good numbers; names (lld-link's former
## longsections, importeddllmain) are LNK1147 above, as link.exe 14.51 has it.
# RUN: lld-link /out:i.exe /entry:main /IGNORE:4075,4044 /nosuchopt main.obj 2>&1 \
# RUN:   | FileCheck --check-prefix=WARNING2 %s

#--- main.s
.text
.global main
main:
	ret

#--- imp.s
.text
.global main
main:
	callq *__imp_f(%rip)
	ret
.global f
f:
	ret
