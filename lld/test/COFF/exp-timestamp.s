// REQUIRES: x86
// F224: link.exe 14.51 /DLL (measured) writes no time into the export file and
// the import library, with and without /Brepro: FFFFFFFF in the .exp's header
// and export directory, archive date -1, content hashes in the members.
// /TIMESTAMP and SOURCE_DATE_EPOCH set the image's stamp only.
// RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
// RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc %s -o main.obj
// RUN: env SOURCE_DATE_EPOCH=1700000000 lld-link -out:a.dll -dll -noentry -export:main main.obj
// RUN: llvm-readobj --file-headers a.dll | FileCheck --check-prefix=EPOCH %s
// EPOCH: TimeDateStamp: {{.*}}(0x6553F100)
// RUN: llvm-readobj --file-headers a.exp | FileCheck --check-prefix=EXP %s
// EXP: TimeDateStamp: {{.*}}(0xFFFFFFFF)
// RUN: llvm-objdump -s -j .edata a.exp | FileCheck --check-prefix=EDATA %s
// EDATA: 0000 00000000 ffffffff
// RUN: mkdir r && lld-link -out:r/a.dll -implib:r/a.lib -dll -noentry -export:main -brepro main.obj
// RUN: mkdir t && lld-link -out:t/a.dll -implib:t/a.lib -dll -noentry -export:main -timestamp:0x12345678 main.obj
// RUN: cmp a.lib r/a.lib
// RUN: cmp a.lib t/a.lib
// RUN: llvm-readobj --file-headers t/a.exp | FileCheck --check-prefix=EXP %s

.text
.globl main
main:
  ret
