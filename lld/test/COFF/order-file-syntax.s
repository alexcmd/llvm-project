# REQUIRES: x86
## The /ORDER file as link.exe 14.51 reads it (probed): ';' begins a comment, also
## after a name, '#' does not; for x86 each name gets a '_' unless it begins with
## '?' or '@', and the messages show it; a name given twice counts where it stands
## last.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc o.s -o o.obj
# RUN: llvm-mc -filetype=obj -triple=i686-windows-msvc p.s -o p.obj
# RUN: rm -rf c1 && mkdir c1 && cp o.txt o.obj c1 && cd c1
# RUN: lld-link /nologo /entry:main /subsystem:console /order:@o.txt o.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# RUN: ls o.exe
# RUN: cd ..
# C1:      {{^}}o.txt : warning LNK4037: '#bb' does not exist; ignored{{$}}
# C1-NEXT: {{^}}o.txt : warning LNK4097: duplicate name 'cc' in order file; using last one{{$}}
# C1-NOT: {{.}}
# RUN: llvm-objdump -d --no-show-raw-insn c1/o.exe | FileCheck --check-prefix=PLACE %s
# PLACE: movl $0x2, %eax
# PLACE: movl $0x1, %eax
# PLACE: movl $0x3, %eax
# RUN: lld-link /nologo /entry:main /subsystem:console /safeseh:no /order:@p.txt p.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# C2:      {{^}}p.txt : warning LNK4037: '__aa' does not exist; ignored{{$}}
# C2-NEXT: {{^}}p.txt : warning LNK4037: '__main' does not exist; ignored{{$}}
# C2-NOT: {{.}}
# RUN: rm -rf c3 && mkdir c3 && cp o.obj c3 && cd c3
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1104 -- lld-link /nologo /entry:main /subsystem:console /order:@none.txt o.obj \
# RUN:   | FileCheck --check-prefix=C3 %s
# RUN: not ls o.exe
# RUN: cd ..
# C3:      {{^}}LINK : fatal error LNK1104: cannot open file 'none.txt'{{$}}
# C3-NOT: {{.}}

#--- o.s
.text
.def "main"; .scl 2; .type 32; .endef
.globl "main"
"main":
  ret
.section .text,"xr",one_only,"aa"
.def "aa"; .scl 2; .type 32; .endef
.globl "aa"
"aa":
  movl $1, %eax
  ret
.section .text,"xr",one_only,"bb"
.def "bb"; .scl 2; .type 32; .endef
.globl "bb"
"bb":
  movl $2, %eax
  ret
.section .text,"xr",one_only,"cc"
.def "cc"; .scl 2; .type 32; .endef
.globl "cc"
"cc":
  movl $3, %eax
  ret
.data
.quad aa
.quad bb
.quad cc

#--- p.s
.text
.def "_main"; .scl 2; .type 32; .endef
.globl "_main"
"_main":
  ret
.section .text,"xr",one_only,"_aa"
.def "_aa"; .scl 2; .type 32; .endef
.globl "_aa"
"_aa":
  ret
.section .text,"xr",one_only,"_bb@4"
.def "_bb@4"; .scl 2; .type 32; .endef
.globl "_bb@4"
"_bb@4":
  ret
.section .text,"xr",one_only,"@cc@4"
.def "@cc@4"; .scl 2; .type 32; .endef
.globl "@cc@4"
"@cc@4":
  ret
.data
.long _aa
.long "_bb@4"
.long "@cc@4"

#--- o.txt
; first
cc ; the third

#bb
bb;x
aa
cc

#--- p.txt
aa
_aa
bb@4
@cc@4
_main
