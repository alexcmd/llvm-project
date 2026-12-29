# REQUIRES: x86
# /guard (link.exe 14.51, every line measured): the options, and the items of
# a comma list, add up in the order given, each to a state of its own. What is
# not in the state is not in the image.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj plain.s -o plain.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj sup.s -o sup.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj imp.s -o imp.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj drv.s -o drv.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj seh.s -o seh.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj fin.s -o fin.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj shared.s -o shared.obj
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj lc.s -o lc.obj
# RUN: llvm-mc -triple=i686-windows-msvc -filetype=obj x86.s -o x86.obj

# The table has the entry point, f (.gfids$y) and, with cf, h: plain.obj has no
# metadata and takes its address.
# FLAGS: GuardCFFunctionCount: [[#COUNT]]
# FLAGS-NEXT: GuardFlags [ ([[F]])

# RUN: lld-link @base.rsp /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:longjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=2
# RUN: lld-link @base.rsp /guard:ehcont
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x403500 -D#COUNT=2
# RUN: lld-link @base.rsp /guard:ehcont,longjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x413500 -D#COUNT=2
# RUN: lld-link @base.rsp /guard:exportsuppress
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0xF500 -D#COUNT=2
# RUN: lld-link @base.rsp /guard:cf,nolongjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x7500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:nolongjmp,cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf,ehcont
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x417500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:ehcont,cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x417500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:CF,EHCont,NoLongJmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x407500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf,ehcont,noehcont
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:noehcont,ehcont,cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x417500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf,noexportsuppress
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf,exportsuppress
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x1F500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf,no
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x100 -D#COUNT=0
# RUN: lld-link @base.rsp /guard:no,cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:longjmp,nolongjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x100 -D#COUNT=0
# RUN: lld-link @base.rsp /guard:ehcont,no,longjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=2
# RUN: lld-link @base.rsp /guard:cf /guard:nolongjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x7500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:nolongjmp /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:ehcont /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x417500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf /guard:ehcont
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x417500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf /guard:no
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x100 -D#COUNT=0
# RUN: lld-link @base.rsp /guard:no /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3
# RUN: lld-link @base.rsp /guard:cf /guard:ehcont /guard:no /guard:longjmp
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=2

# The EH continuation and longjmp tables do not get lost.
# RUN: lld-link @base.rsp /guard:ehcont /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=TABLES
# TABLES: GuardLongJumpTargetCount: 1
# TABLES: GuardEHContinuationCount: 1
# RUN: lld-link @base.rsp /guard:ehcont
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=EHONLY
# EHONLY: GuardLongJumpTargetCount: 0
# EHONLY: GuardEHContinuationCount: 1

# CF_INSTRUMENTED needs an instrumented object.
# RUN: lld-link /nologo /nodefaultlib /subsystem:console /out:p.exe /entry:h plain.obj lc.obj /guard:cf
# RUN: llvm-readobj --coff-load-config p.exe | FileCheck %s --check-prefix=FLAGS -DF=0x17400 -D#COUNT=1

# An exported function that is in the table for no other reason: flag 2, and
# every table has the flag byte.
# RUN: lld-link @base.rsp /guard:cf,ehcont /noimplib /export:e
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=EXPORT
# EXPORT: GuardFlags [ (0x10417500)
# EXPORT: CF_FUNCTION_TABLE_SIZE_5BYTES (0x10000000)
# EXPORT: GuardFidTable [
# EXPORT-COUNT-1: flags 2
# EXPORT-NOT: flags
# EXPORT: GuardLJmpTable [
# EXPORT-NEXT: {{^ *}}0x14000{{[0-9A-F]{4}$}}
# EXPORT: GuardEHContTable [
# EXPORT-NEXT: {{^ *}}0x14000{{[0-9A-F]{4}$}}
# RUN: lld-link @base.rsp /guard:cf,noexportsuppress /noimplib /export:e
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=4
# RUN: lld-link @base.rsp /guard:longjmp /noimplib /export:e
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x13500 -D#COUNT=2
# exportsuppress does not enable the suppression in a DLL.
# RUN: lld-link @base.rsp /guard:cf,exportsuppress /noimplib /dll /out:a.dll
# RUN: llvm-readobj --coff-load-config a.dll | FileCheck %s --check-prefix=FLAGS -DF=0x17500 -D#COUNT=3

# /GUARDSYM:<name>,S, __declspec(guard(suppress)): flag 1.
# RUN: lld-link @base.rsp sup.obj /guard:cf
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=SUPPRESS
# SUPPRESS: GuardCFFunctionCount: 4
# SUPPRESS-NEXT: GuardFlags [ (0x10017500)
# SUPPRESS: GuardFidTable [
# SUPPRESS-COUNT-1: flags 1
# SUPPRESS-NOT: flags

# In an object the option is ignored.
# RUN: lld-link @base.rsp drv.obj 2>&1 | FileCheck %s --check-prefix=DRECTVE
# DRECTVE: {{^}}drv.obj : warning LNK4229: invalid directive '/guard:cf' encountered; ignored{{$}}
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=FLAGS -DF=0x100 -D#COUNT=0

# /guard:ehcont and an __except of an object without the metadata: every
# address the scope table names is a target (8, and ehtarget of main.obj).
# RUN: lld-link @base.rsp seh.obj /guard:ehcont 2>&1 | FileCheck %s --check-prefix=SEH
# SEH: {{^}}seh.obj : warning LNK4291: module may contain '__except' (Structured Exception Handling) but was not compiled with /guard:ehcont; generating conservative metadata{{$}}
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=SEHCOUNT
# SEHCOUNT: GuardEHContinuationCount: 9
# RUN: lld-link @base.rsp seh.obj /guard:cf 2>&1 | count 0
# RUN: lld-link @base.rsp seh.obj /guard:ehcont /ignore:4291 2>&1 | count 0
# An x64 function with __finally alone has no EHANDLER flag and adds nothing.
# RUN: lld-link @base.rsp fin.obj /guard:ehcont 2>&1 | count 0
# RUN: llvm-readobj --coff-load-config a.exe | FileCheck %s --check-prefix=EHONLY
# An .xdata that is not of one function (not a COMDAT) is not read.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1386 -- lld-link @base.rsp shared.obj /guard:ehcont | FileCheck %s --check-prefix=UNKNOWN
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1386 -- lld-link @base.rsp shared.obj /guard:ehcont /force | FileCheck %s --check-prefix=UNKNOWN
# UNKNOWN: {{^}}shared.obj : error LNK2047: module contains C++ EH or complex EH metadata but was not compiled with /guard:ehcont{{$}}
# UNKNOWN-NEXT: {{^}}a.exe : fatal error LNK1386: could not generate metadata for one or more modules not compiled with /guard:ehcont; use /force:guardehcont to link anyways{{$}}
# RUN: lld-link @base.rsp shared.obj /guard:ehcont /force:guardehcont 2>&1 | FileCheck %s --check-prefix=FORCED
# FORCED: {{^}}shared.obj : error LNK2047:
# FORCED-NEXT: {{^}}a.exe : warning LNK4088: image being generated due to /FORCE option; image may not run{{$}}
# RUN: lld-link @base.rsp shared.obj /guard:cf 2>&1 | count 0

# The delay import address table has a .didat of its own in a guarded image:
# writable in the file, the loader protects it.
# RUN: lld-link @base.rsp /out:d.exe imp.obj %p/Inputs/std64.lib /delayload:std64.dll /alternatename:__delayLoadHelper2=main /guard:cf
# RUN: llvm-readobj --sections --coff-imports d.exe | FileCheck %s --check-prefix=DIDAT
# DIDAT: Name: .didat
# DIDAT-NEXT: VirtualSize: 0x10
# DIDAT-NEXT: VirtualAddress: 0x[[#%X,RVA:]]
# DIDAT: Characteristics [ (0xC0000040)
# DIDAT: ImportAddressTable: 0x[[#%X,RVA]]
# RUN: lld-link @base.rsp /out:d.exe imp.obj %p/Inputs/std64.lib /delayload:std64.dll /alternatename:__delayLoadHelper2=main
# RUN: llvm-readobj --sections d.exe | FileCheck %s --check-prefix=NODIDAT
# NODIDAT-NOT: .didat

# Errors.
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1272 -- lld-link @base.rsp /merge:.didat=.rdata | FileCheck %s --check-prefix=MERGE
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1272 -- lld-link @base.rsp /merge:.data=.didat | FileCheck %s --check-prefix=MERGE
# MERGE: {{^}}LINK : fatal error LNK1272: cannot merge '.didat' with any section{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link @base.rsp /guard:cf,bogus | FileCheck %s --check-prefix=BAD1
# BAD1: {{^}}LINK : fatal error LNK1117: syntax error in option 'guard:cf,bogus'{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link @base.rsp /guard:nocf | FileCheck %s --check-prefix=BAD2
# BAD2: {{^}}LINK : fatal error LNK1117: syntax error in option 'guard:nocf'{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1117 -- lld-link @base.rsp /guard:cf, | FileCheck %s --check-prefix=BAD3
# BAD3: {{^}}LINK : fatal error LNK1117: syntax error in option 'guard:cf,'{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1146 -- lld-link @base.rsp /guard: | FileCheck %s --check-prefix=EMPTY
# EMPTY: {{^}}LINK : fatal error LNK1146: no argument specified with option '/guard:'{{$}}
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1246 -- lld-link /nologo /nodefaultlib /subsystem:console /safeseh:no /out:x86.exe /entry:main x86.obj /guard:ehcont | FileCheck %s --check-prefix=X86
# X86: {{^}}LINK : fatal error LNK1246: '/GUARD:EHCONT' not compatible with 'x86' target machine; link without '/GUARD:EHCONT'{{$}}
# RUN: lld-link /nologo /nodefaultlib /subsystem:console /safeseh:no /out:x86.exe /entry:main x86.obj /guard:ehcont,noehcont 2>&1 | count 0
# RUN: lld-link /nologo /nodefaultlib /subsystem:console /safeseh:no /out:x86.exe /entry:main x86.obj /guard:cf 2>&1 | FileCheck %s --check-prefix=NOCONFIG
# NOCONFIG: {{^}}LINK : warning LNK4266: missing load config symbol for image built with /GUARD{{$}}
# RUN: lld-link /nologo /nodefaultlib /subsystem:console /safeseh:no /out:x86.exe /entry:main x86.obj /guard:cf /ignore:4266 2>&1 | count 0

#--- base.rsp
/nologo /nodefaultlib /subsystem:console /opt:noref,noicf /entry:main /out:a.exe main.obj plain.obj lc.obj
#--- main.s
        .def @feat.00; .scl 3; .type 0; .endef
        .globl @feat.00
@feat.00 = 0x4800
        .def main; .scl 2; .type 32; .endef
        .globl main
        .p2align 4
main:
        nop
ljtarget:
        nop
ehtarget:
        ret
        .def f; .scl 2; .type 32; .endef
        .globl f
        .p2align 4
f:
        ret
        .def e; .scl 2; .type 32; .endef
        .globl e
        .p2align 4
e:
        ret
        .data
fp:     .quad f
        .section .gfids$y,"dr"
        .symidx f
        .section .gljmp$y,"dr"
        .symidx ljtarget
        .section .gehcont$y,"dr"
        .symidx ehtarget
#--- plain.s
        .def h; .scl 2; .type 32; .endef
        .globl h
        .p2align 4
h:
        ret
        .data
hp:     .quad h
#--- lc.s
        .section .rdata,"dr"
        .globl _load_config_used
        .p2align 3
_load_config_used:
        .long 312
        .fill 124, 1, 0
        .quad __guard_fids_table
        .quad __guard_fids_count
        .long __guard_flags
        .fill 12, 1, 0
        .quad __guard_iat_table
        .quad __guard_iat_count
        .quad __guard_longjmp_table
        .quad __guard_longjmp_count
        .fill 72, 1, 0
        .quad __guard_eh_cont_table
        .quad __guard_eh_cont_count
        .fill 32, 1, 0
#--- sup.s
        .def @feat.00; .scl 3; .type 0; .endef
        .globl @feat.00
@feat.00 = 0x800
        .def s1; .scl 2; .type 32; .endef
        .globl s1
        .p2align 4
s1:
        ret
        .section .gfids$y,"dr"
        .symidx s1
        .section .drectve,"yn"
        .ascii " /GUARDSYM:s1,S"
#--- drv.s
        .section .drectve,"yn"
        .ascii " /guard:cf"
#--- seh.s
        .globl __C_specific_handler
__C_specific_handler:
        ret
        .def try; .scl 2; .type 32; .endef
        .section .text,"xr",one_only,try
        .globl try
        .p2align 4
try:
        .seh_proc try
        .seh_handler __C_specific_handler, @unwind, @except
        .seh_handlerdata
        .long 3
        .long (b1)@IMGREL, (e1)@IMGREL, 1, (h1)@IMGREL
        .long (b2)@IMGREL, (e2)@IMGREL, (filt)@IMGREL, (e2)@IMGREL
        .long (b3)@IMGREL, (e3)@IMGREL, (filt)@IMGREL, 0
        .section .text,"xr",one_only,try
b1:     nop
e1:     nop
h1:     nop
b2:     nop
e2:     nop
b3:     nop
e3:     ret
        .seh_endproc
        .def filt; .scl 2; .type 32; .endef
        .section .text,"xr",one_only,filt
        .globl filt
        .p2align 4
filt:
        ret
#--- fin.s
        .globl __C_specific_handler
__C_specific_handler:
        ret
        .def try; .scl 2; .type 32; .endef
        .section .text,"xr",one_only,try
        .globl try
        .p2align 4
try:
        .seh_proc try
        .seh_handler __C_specific_handler, @unwind
        .seh_handlerdata
        .long 1
        .long (b3)@IMGREL, (e3)@IMGREL, (filt)@IMGREL, 0
        .section .text,"xr",one_only,try
b1:     nop
e1:     nop
h1:     nop
b2:     nop
e2:     nop
b3:     nop
e3:     ret
        .seh_endproc
        .def filt; .scl 2; .type 32; .endef
        .section .text,"xr",one_only,filt
        .globl filt
        .p2align 4
filt:
        ret
#--- shared.s
        .globl __C_specific_handler
__C_specific_handler:
        ret
        .def try; .scl 2; .type 32; .endef
        .globl try
        .p2align 4
try:
        .seh_proc try
        .seh_handler __C_specific_handler, @unwind, @except
        .seh_handlerdata
        .long 1
        .long (b1)@IMGREL, (e1)@IMGREL, 1, (h1)@IMGREL
        .text
b1:     nop
e1:     nop
h1:     nop
b2:     nop
e2:     nop
b3:     nop
e3:     ret
        .seh_endproc
        .def filt; .scl 2; .type 32; .endef
        .globl filt
        .p2align 4
filt:
        ret
#--- imp.s
        .def @feat.00; .scl 3; .type 0; .endef
        .globl @feat.00
@feat.00 = 0x800
        .def callit; .scl 2; .type 32; .endef
        .globl callit
        .p2align 4
callit:
        callq *__imp_ExitProcess(%rip)
        ret
#--- x86.s
        .def _main; .scl 2; .type 32; .endef
        .globl _main
_main:
        ret
