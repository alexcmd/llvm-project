# REQUIRES: x86
# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple i686-windows-msvc main.s -filetype=obj -o main.obj
# RUN: llvm-mc -triple i686-windows-msvc code.s -filetype=obj -o code.obj
# RUN: llvm-mc -triple i686-windows-msvc data.s -filetype=obj -o data.obj
# RUN: llvm-mc -triple i686-windows-msvc rdtext.s -filetype=obj -o rdtext.obj

# openrt I-51 G5: link.exe (x86) builds a SafeSEH table by default when every
# object with code has the SafeSEH bit (@feat.00 bit 0). An object with code
# and without the bit makes the image a non-SafeSEH one without a message;
# only an explicit /SAFESEH (the last of /SAFESEH and /SAFESEH:NO) is an
# error (LNK2026, LNK1281). Objects without code (empty .text, data only)
# need no bit; a non-empty section named .text counts as code whatever its
# flags.

# RUN: lld-link main.obj data.obj -out:t1.exe -entry:main
# RUN: llvm-readobj --file-headers --coff-load-config t1.exe | FileCheck %s --check-prefix=TABLE
# RUN: lld-link main.obj data.obj -safeseh -out:t2.exe -entry:main
# RUN: llvm-readobj --file-headers --coff-load-config t2.exe | FileCheck %s --check-prefix=TABLE

# RUN: lld-link main.obj code.obj -out:t3.exe -entry:main 2>&1 | count 0
# RUN: llvm-readobj --file-headers --coff-load-config t3.exe | FileCheck %s --check-prefix=NOTABLE
# RUN: lld-link main.obj code.obj -safeseh -safeseh:no -out:t4.exe -entry:main
# RUN: llvm-readobj --file-headers --coff-load-config t4.exe | FileCheck %s --check-prefix=NOTABLE

# RUN: not lld-link main.obj code.obj -safeseh -out:t5.exe -entry:main 2>&1 | FileCheck %s --check-prefix=ERR-CODE
# RUN: not lld-link main.obj code.obj -safeseh:no -safeseh -out:t5.exe -entry:main 2>&1 | FileCheck %s --check-prefix=ERR-CODE
# RUN: not lld-link main.obj rdtext.obj -safeseh -out:t6.exe -entry:main 2>&1 | FileCheck %s --check-prefix=ERR-RDTEXT

# TABLE-NOT: IMAGE_DLL_CHARACTERISTICS_NO_SEH
# TABLE: LoadConfig [
# TABLE:   SEHandlerTable: 0x{{[1-9A-F]}}
# TABLE:   SEHandlerCount: 1
# TABLE: SEHTable [

# NOTABLE: Characteristics [
# NOTABLE-NOT: IMAGE_DLL_CHARACTERISTICS_NO_SEH
# NOTABLE: ]
# NOTABLE: LoadConfig [
# NOTABLE:   SEHandlerTable: 0x0
# NOTABLE:   SEHandlerCount: 0
# NOTABLE-NOT: SEHTable

# ERR-CODE: /safeseh: code.obj is not compatible with SEH
# ERR-RDTEXT: /safeseh: rdtext.obj is not compatible with SEH

#--- main.s
        .def     @feat.00; .scl 3; .type 0; .endef
        .globl  @feat.00
@feat.00 = 1

        .def     _main; .scl 2; .type 32; .endef
        .section        .text,"xr",one_only,_main
        .globl  _main
_main:
        call _my_handler
        movl $42, %eax
        ret

        .def     _my_handler; .scl 3; .type 32; .endef
        .section        .text,"xr",one_only,_my_handler
_my_handler:
        ret
.safeseh _my_handler

        .section .rdata,"dr"
        .p2align 2
.globl __load_config_used
__load_config_used:
        .long 72
        .fill 60, 1, 0
        .long ___safe_se_handler_table
        .long ___safe_se_handler_count

#--- code.s
        .text
        .globl _nf
_nf:
        movl $7, %eax
        ret

#--- data.s
        .text
        .data
        .globl _dv
_dv:
        .long 5

#--- rdtext.s
        .section .text,"dr"
        .globl _dd
_dd:
        .long 5
