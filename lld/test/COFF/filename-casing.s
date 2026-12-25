# REQUIRES: x86

# RUN: mkdir -p %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc -o %t.dir/MixedCase.obj %s
# RUN: env LLD_IN_TEST=1 not lld-link /entry:main %t.dir/MixedCase.obj 2>&1 | FileCheck -check-prefix=OBJECT %s

# RUN: llvm-lib /out:%t.dir/MixedCase.lib %t.dir/MixedCase.obj
# RUN: env LLD_IN_TEST=1 not lld-link /machine:x64 /entry:main /out:%t.exe %t.dir/MixedCase.lib 2>&1 | FileCheck -check-prefix=ARCHIVE %s

# OBJECT: {{.*}}MixedCase.obj : error LNK2001: unresolved external symbol f
# ARCHIVE: {{^}}MixedCase.lib(MixedCase.obj) : error LNK2001: unresolved external symbol f

.globl main
main:
	callq	f
