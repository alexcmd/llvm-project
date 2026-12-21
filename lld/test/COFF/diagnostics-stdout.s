// REQUIRES: x86
// link.exe 14.51 (probed) writes every diagnostic to stdout and nothing to
// stderr: warnings, errors, fatal errors, /VERBOSE and the
// "   Creating library X.lib and object X.exp" line ("   Creating library
// X.lib" under /NOEXP, "   Creating object Y.exp" under /NOIMPLIB, nothing
// under both). One stream keeps the order when both go to one file. MinGW
// mode keeps stderr.
// RUN: split-file %s %t.dir && cd %t.dir
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc undef.s -o undef.obj

// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main undef.obj /nosuchopt > out1.txt 2> err1.txt
// RUN: FileCheck --check-prefix=ERR --input-file=out1.txt %s
// RUN: count 0 < err1.txt
// ERR:      LINK : warning LNK4044: unrecognized option '/nosuchopt'; ignored
// ERR-NEXT: undef.obj : error LNK2001: unresolved external symbol f
// ERR-NEXT: a.exe : fatal error LNK1120: 1 unresolved externals

// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main main.obj nosuch-f220.obj > out2.txt 2> err2.txt
// RUN: FileCheck --check-prefix=FATAL --input-file=out2.txt %s
// RUN: count 0 < err2.txt
// FATAL: LINK : fatal error LNK1181: cannot open input file 'nosuch-f220.obj'

// RUN: lld-link -out:b.dll -dll -noentry -export:main main.obj > out3.txt 2> err3.txt
// RUN: FileCheck --check-prefix=IMPLIB --input-file=out3.txt %s
// RUN: count 0 < err3.txt
// IMPLIB: {{^}}   Creating library b.lib and object b.exp{{$}}
// RUN: ls b.lib b.exp
// RUN: lld-link -out:c.dll -dll -noentry -export:main -implib:x.lib main.obj > out4.txt 2> err4.txt
// RUN: FileCheck --check-prefix=IMPLIB2 --input-file=out4.txt %s
// RUN: count 0 < err4.txt
// IMPLIB2: {{^}}   Creating library x.lib and object x.exp{{$}}
// RUN: ls x.lib x.exp
// RUN: lld-link -out:d.dll -dll -noentry -export:main -noimplib main.obj > out5.txt 2> err5.txt
// RUN: FileCheck --check-prefix=NOIMPLIB --input-file=out5.txt %s
// RUN: count 0 < err5.txt
// RUN: ls d.exp
// RUN: not ls d.lib
// NOIMPLIB: {{^}}   Creating object d.exp{{$}}
// RUN: lld-link -out:g.dll -dll -noentry -export:main -noexp main.obj > out8.txt 2> err8.txt
// RUN: FileCheck --check-prefix=NOEXP --input-file=out8.txt %s
// RUN: count 0 < err8.txt
// RUN: ls g.lib
// RUN: not ls g.exp
// NOEXP: {{^}}   Creating library g.lib{{$}}
// RUN: lld-link -out:h.dll -dll -noentry -export:main -noexp -noimplib main.obj > out9.txt 2> err9.txt
// RUN: count 0 < out9.txt
// RUN: count 0 < err9.txt
// RUN: not ls h.lib
// RUN: not ls h.exp

// RUN: lld-link -out:e.exe -entry:main main.obj -verbose > out6.txt 2> err6.txt
// RUN: FileCheck --check-prefix=VERBOSE --input-file=out6.txt %s
// RUN: count 0 < err6.txt
// VERBOSE: Reading main.obj

// RUN: lld-link -lldmingw -out:f.exe -entry:main main.obj --xyz -export:main > out7.txt 2> err7.txt
// RUN: count 0 < out7.txt
// RUN: FileCheck --check-prefix=MINGW --input-file=err7.txt %s
// MINGW: warning: ignoring unknown argument '--xyz'

//--- main.s
.text
.globl main
main:
  ret

//--- undef.s
.text
.globl main
main:
  call f
  ret
