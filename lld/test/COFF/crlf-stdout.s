// REQUIRES: x86
// F234: link.exe 14.51 (measured bytes) ends every line it writes to stdout
// with CRLF: warnings, errors, the unresolved symbols and LNK1120, fatal
// errors, /VERBOSE, /TIME and "Creating library", on a pipe and in a file
// alike. FileCheck drops the CR, so the bytes are checked by a script.
// LLD_IN_TEST=1: an exit ends the first run, which must print.
// RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc main.s -o main.obj
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc undef.s -o undef.obj

/// A warning, two errors and LNK1120, in a file and on a pipe.
// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main undef.obj /nosuchopt > out1.txt
// RUN: %python %p/Inputs/check-crlf.py out1.txt 4
// RUN: FileCheck --check-prefix=ERR --input-file=out1.txt %s
// ERR:      LINK : warning LNK4044: unrecognized option '/nosuchopt'; ignored
// ERR-COUNT-2: error LNK{{2001|2019}}: unresolved external symbol
// ERR:      a.exe : fatal error LNK1120: 2 unresolved externals
// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main undef.obj /nosuchopt \
// RUN:   | %python %p/Inputs/check-crlf.py - 4

/// A fatal error; /WX.
// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main main.obj nosuch-f234.obj \
// RUN:   | %python %p/Inputs/check-crlf.py - 1
// RUN: env LLD_IN_TEST=1 not lld-link -out:a.exe -entry:main main.obj /nosuchopt /wx \
// RUN:   | %python %p/Inputs/check-crlf.py - 2

/// "Creating library", /VERBOSE, /TIME; both streams in one file.
// RUN: lld-link -out:b.dll -dll -noentry -export:main main.obj > out2.txt 2>&1
// RUN: %python %p/Inputs/check-crlf.py out2.txt 1
// RUN: lld-link -out:c.exe -entry:main main.obj -verbose > out3.txt 2>&1
// RUN: %python %p/Inputs/check-crlf.py out3.txt 2
// RUN: lld-link -out:c.exe -entry:main main.obj -time > out4.txt 2>&1
// RUN: %python %p/Inputs/check-crlf.py out4.txt 3

/// The logo (F228) and a message after it: no line ends in CR CR LF.
// RUN: env LINK= LLD_IN_TEST=1 not lld-link nosuch-f234.obj > out5.txt
// RUN: %python %p/Inputs/check-crlf.py out5.txt 4

/// MinGW mode keeps its stdout as it was: the linker's "--version" ends in LF.
// RUN: lld-link -lldmingw --version > out6.txt
// RUN: not %python %p/Inputs/check-crlf.py out6.txt 1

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
  call g
  ret
