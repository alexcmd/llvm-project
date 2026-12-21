# REQUIRES: x86
# F148: link.exe expands '*' and '?' in input file names, also inside response
# files (MSBuild always passes the inputs in one; vcpkg autolink passes
# "<dir>\*.lib"). Matches replace the pattern in name order and keep the
# directory as written; the file-name part matches without regard to case; a
# wildcard in the directory part, or no match, drops the argument silently;
# directories are skipped; the first input names the output.

# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: mkdir -p libs/dir.lib
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows main.s -o main.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows a.s -o a.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows a.s -o z.obj
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows b.s -o b.obj
# RUN: llvm-lib -out:libs/a.lib a.obj
# RUN: llvm-lib -out:libs/z.lib z.obj
# RUN: llvm-lib -out:libs/b.lib b.obj

# RUN: lld-link -entry:main -subsystem:console -verbose @star.rsp 2>&1 | FileCheck %s --check-prefix=STAR
# STAR: Command line: {{.*}} main.obj libs/a.lib libs/b.lib libs/z.lib -out:star.exe{{$}}

# RUN: lld-link -entry:main -subsystem:console -verbose @quest.rsp 2>&1 | FileCheck %s --check-prefix=QUEST
# QUEST: Command line: {{.*}} main.obj libs/z.lib libs/a.lib libs/b.lib libs/z.lib -out:quest.exe{{$}}

# RUN: env LLD_IN_TEST=1 not lld-link -entry:main -subsystem:console -verbose @none.rsp 2>&1 | FileCheck %s --check-prefix=NONE --implicit-check-not=LNK1181
# NONE: Command line: {{.*}} main.obj -out:none.exe{{$}}
# NONE: main.obj : error LNK2001: unresolved external symbol foo

# RUN: lld-link -entry:main -subsystem:console @noout.rsp
# RUN: llvm-readobj --file-headers main.exe | FileCheck %s --check-prefix=NOOUT
# NOOUT: Format: COFF-x86-64

#--- star.rsp
main.obj "libs/*.lib" -out:star.exe
#--- quest.rsp
main.obj libs/Z*.LIB libs/?.lib -out:quest.exe
#--- none.rsp
main.obj "libs/x*.lib" "li?s/a.lib" -out:none.exe
#--- noout.rsp
ma*n.obj libs/*
#--- main.s
        .globl main
main:
        call foo
        call bar
        ret
#--- a.s
        .globl foo
foo:
        ret
#--- b.s
        .globl bar
bar:
        ret
