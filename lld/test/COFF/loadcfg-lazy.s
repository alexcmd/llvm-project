# REQUIRES: x86
# openrt I-51: link.exe 14.51 takes _load_config_used out of a library only
# when it records something there (SafeSEH handlers on x86, /guard:cf,
# /dependentloadflag); a /NOENTRY DLL or a custom entry point gets none. An
# object's definition is always used. The x86 directory size is 0x40 whatever
# the structure's Size field says.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple i686-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-mc -triple i686-windows-msvc -filetype=obj sx.s -o sx.obj
# RUN: llvm-mc -triple i686-windows-msvc -filetype=obj lc.s -o lc.obj
# RUN: llvm-lib -machine:x86 -out:lc.lib lc.obj
# RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj main64.s -o main64.obj
# RUN: llvm-mc -triple x86_64-windows-msvc -filetype=obj lc64.s -o lc64.obj
# RUN: llvm-lib -machine:x64 -out:lc64.lib lc64.obj

# RUN: lld-link -dll -noentry main.obj lc.lib -out:a.dll
# RUN: llvm-readobj --file-headers a.dll | FileCheck --check-prefix=NONE %s
# RUN: lld-link -dll -entry:f main.obj lc.lib -out:b.dll
# RUN: llvm-readobj --file-headers b.dll | FileCheck --check-prefix=NONE %s
# RUN: lld-link -dll -noentry main64.obj lc64.lib -out:c.dll
# RUN: llvm-readobj --file-headers c.dll | FileCheck --check-prefix=NONE %s
# NONE: LoadConfigTableRVA: 0x0
# NONE: LoadConfigTableSize: 0x0

# RUN: lld-link -dll -noentry main.obj sx.obj lc.lib -out:d.dll
# RUN: llvm-readobj --file-headers --coff-load-config d.dll | FileCheck --check-prefixes=X86,SEH %s
# RUN: lld-link -dll -noentry main.obj lc.lib -dependentloadflag:0x800 -out:e.dll
# RUN: llvm-readobj --file-headers e.dll | FileCheck --check-prefix=X86 %s
# RUN: lld-link -dll -noentry main.obj lc.obj -out:f.dll
# RUN: llvm-readobj --file-headers f.dll | FileCheck --check-prefix=X86 %s
# X86: LoadConfigTableSize: 0x40
# link.exe 14.51 (measured): the handler of sx.obj is not taken from a library's
# load config of this size; it prints LNK4239 and leaves the count at 0.
# SEH: SEHandlerCount: 0

# RUN: lld-link -dll -noentry main64.obj lc64.lib -dependentloadflag:0x800 -out:g.dll
# RUN: llvm-readobj --file-headers g.dll | FileCheck --check-prefix=X64 %s
# RUN: lld-link -dll -noentry main64.obj lc64.obj -out:h.dll
# RUN: llvm-readobj --file-headers h.dll | FileCheck --check-prefix=X64 %s
# X64: LoadConfigTableSize: 0x140

#--- main.s
        .def    @feat.00; .scl 3; .type 0; .endef
        .globl  @feat.00
@feat.00 = 1
        .text
        .globl  _f
_f:
        movl    $1, %eax
        retl    $12

#--- sx.s
        .def    @feat.00; .scl 3; .type 0; .endef
        .globl  @feat.00
@feat.00 = 1
        .text
        .def    _h; .scl 3; .type 32; .endef
_h:
        xorl    %eax, %eax
        retl
        .section .sxdata,"dr"
        .symidx _h

#--- lc.s
        .def    @feat.00; .scl 3; .type 0; .endef
        .globl  @feat.00
@feat.00 = 1
        .section .rdata,"dr"
        .globl  __load_config_used
        .p2align 2
__load_config_used:
        .long   0xc0
        .fill   0xbc, 1, 0

#--- main64.s
        .text
        .globl  f
f:
        movl    $1, %eax
        retq

#--- lc64.s
        .section .rdata,"dr"
        .globl  _load_config_used
        .p2align 3
_load_config_used:
        .long   0x140
        .fill   0x13c, 1, 0
