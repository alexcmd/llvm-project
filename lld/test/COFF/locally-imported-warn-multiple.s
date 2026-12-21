# REQUIRES: x86

# RUN: mkdir -p %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc -o %t.dir/locally-imported-def.obj %S/Inputs/locally-imported-def.s
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc -o %t.dir/locally-imported-imp1.obj %S/Inputs/locally-imported-imp.s
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc -o %t.dir/locally-imported-imp2.obj %S/Inputs/locally-imported-imp.s
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc -o %t.obj %s
# RUN: lld-link /entry:main %t.dir/locally-imported-def.obj %t.dir/locally-imported-imp1.obj %t.dir/locally-imported-imp2.obj %t.obj 2>&1 | FileCheck %s

# CHECK: LINK : warning LNK4217: symbol 'f' defined in 'locally-imported-def.obj' is imported by 'locally-imported-imp1.obj'
# CHECK-NEXT: LINK : warning LNK4217: symbol 'f' defined in 'locally-imported-def.obj' is imported by 'locally-imported-imp2.obj'

.globl main
main:
	ret
