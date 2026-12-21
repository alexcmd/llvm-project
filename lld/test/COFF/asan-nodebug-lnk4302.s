// REQUIRES: x86
// LNK4302 as link.exe 14.51.36260 (probed with cl /fsanitize=address objects
// and VCASAN.lib): a link without debug info whose symbol table holds a
// defined __you_must_link_with_VCAsan_lib warns once, before any
// unresolved-symbol error; /ignore:4302 silences it; /WX makes it LNK1218,
// exit 4302, no output.
// RUN: split-file %s %t.dir && cd %t.dir
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc plain.s -o plain.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc undef.s -o undef.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc vcasan.s -o vcasan.obj
// RUN: llvm-mc -filetype=obj -triple=i386-windows-msvc main32.s -o main32.obj
// RUN: llvm-mc -filetype=obj -triple=i386-windows-msvc vcasan32.s -o vcasan32.obj
// RUN: llvm-lib -out:vcasan.lib vcasan.obj
// RUN: llvm-lib -out:vcasan32.lib vcasan32.obj

// The object pulls the marker with /INCLUDE (as cl objects do): no /debug,
// /debug:none, or /debug:none given last warns, for an .exe and a .dll.
// RUN: lld-link -out:a.exe -entry:main -subsystem:console main.obj vcasan.lib 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:b.exe -entry:main -subsystem:console main.obj vcasan.lib -debug:none 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:c.exe -entry:main -subsystem:console main.obj vcasan.lib -debug -debug:none 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: lld-link -out:d.dll -dll -noentry main.obj vcasan.lib 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// WARN: LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting
// WARN-NOT: LNK4302

// Any definition of the marker counts, even an unreferenced one.
// RUN: lld-link -out:e.exe -entry:main -subsystem:console plain.obj vcasan.obj 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s

// x86: the C name carries the leading underscore.
// RUN: lld-link -out:f.exe -machine:x86 -safeseh:no -entry:main -subsystem:console main32.obj vcasan32.lib 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s

// Debug info on, the marker only in an unloaded archive member, or
// /ignore:4302: silent.
// RUN: lld-link -out:g.exe -entry:main -subsystem:console main.obj vcasan.lib -debug 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:h.exe -entry:main -subsystem:console main.obj vcasan.lib -debug:none -debug 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:i.exe -entry:main -subsystem:console plain.obj vcasan.lib 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:j.exe -entry:main -subsystem:console main.obj vcasan.lib -ignore:4302 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// RUN: lld-link -out:k.exe -entry:main -subsystem:console main.obj vcasan.lib -wx -ignore:4302 2>&1 \
// RUN:   | FileCheck --allow-empty --check-prefix=NOWARN %s
// NOWARN-NOT: LNK4302

// The warning comes before the unresolved-symbol errors.
// RUN: env LLD_IN_TEST=1 not lld-link -out:l.exe -entry:main -subsystem:console undef.obj vcasan.lib 2>&1 \
// RUN:   | FileCheck --check-prefix=ORDER %s
// ORDER: LINK : warning LNK4302:
// ORDER: undef.obj : error LNK2001: unresolved external symbol f
// ORDER: l.exe : fatal error LNK1120: 1 unresolved externals

// The import library line comes first (link.exe 14.51.36260, probed).
// RUN: lld-link -out:n.dll -dll -noentry main.obj vcasan.lib -export:main 2>&1 \
// RUN:   | FileCheck --check-prefix=IMPLIB %s
// IMPLIB:      {{^}}   Creating library n.lib and object n.exp{{$}}
// IMPLIB-NEXT: LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting

// /wx: LNK1218 right after it; the link stops there (no undefined-symbol
// error) and writes nothing.
// RUN: env LLD_IN_TEST=1 not lld-link -out:m.exe -entry:main -subsystem:console undef.obj vcasan.lib -wx 2>&1 \
// RUN:   | FileCheck --check-prefix=WX %s
// RUN: not ls m.exe
// WX:      LINK : warning LNK4302: please add '/DEBUG' to the link command line for better ASAN error reporting
// WX-NEXT: LINK : error LNK1218: warning treated as error; no output file generated
// WX-NOT:  undefined symbol

#--- main.s
        .text
        .globl main
main:
        retq

        .section .drectve, "yn"
        .ascii " /INCLUDE:__you_must_link_with_VCAsan_lib"

#--- plain.s
        .text
        .globl main
main:
        retq

#--- undef.s
        .text
        .globl main
main:
        callq f
        retq

        .section .drectve, "yn"
        .ascii " /INCLUDE:__you_must_link_with_VCAsan_lib"

#--- vcasan.s
        .data
        .globl __you_must_link_with_VCAsan_lib
__you_must_link_with_VCAsan_lib:
        .long 0

#--- main32.s
        .text
        .globl _main
_main:
        retl

        .section .drectve, "yn"
        .ascii " /INCLUDE:___you_must_link_with_VCAsan_lib"

#--- vcasan32.s
        .data
        .globl ___you_must_link_with_VCAsan_lib
___you_must_link_with_VCAsan_lib:
        .long 0
