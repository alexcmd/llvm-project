// #embed takes binary data: a byte order mark at its start is no encoding of
// a source (seventh review, M13), and a file remapped to another one gives the
// bytes of that one with a source character set too (M12). An #include of a
// UTF-16 file is still refused.

// RUN: rm -rf %t && split-file %s %t
// RUN: %python -c "import sys; open(sys.argv[1] + '/u16.dat', 'wb').write(bytes.fromhex('fffe4100')); open(sys.argv[1] + '/u16be.dat', 'wb').write(bytes.fromhex('feff0041')); open(sys.argv[1] + '/a.dat', 'wb').write(bytes.fromhex('6f6e65e9')); open(sys.argv[1] + '/b.dat', 'wb').write(bytes.fromhex('54574fe8'))" %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c23 -emit-llvm -o - %t/e.c | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c23 -fms-cl-rules -fms-source-charset=windows-1252 -emit-llvm -o - %t/e.c | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c23 -emit-llvm -o - %t/e.c | FileCheck %s
// CHECK-DAG: @le = {{.*}}c"\FF\FEA\00"
// CHECK-DAG: @be = {{.*}}c"\FE\FF\00A"
// RUN: not %clang_cc1 -std=c23 -fsyntax-only %t/inc.c 2>&1 | FileCheck --check-prefix=INC %s
// RUN: not %clang_cc1 -std=c23 -fms-cl-rules -fms-source-charset=windows-1252 -fsyntax-only %t/inc.c 2>&1 | FileCheck --check-prefix=INC %s
// INC: UTF-16 (LE) byte order mark detected
// INC-NOT: error:

// RUN: cd %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c23 -remap-file "a.dat;b.dat" -emit-llvm -o - r.c | FileCheck --check-prefix=REMAP %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c23 -fms-cl-rules -fms-source-charset=windows-1252 -remap-file "a.dat;b.dat" -emit-llvm -o - r.c | FileCheck --check-prefix=REMAP %s
// REMAP: @d = {{.*}}c"TWO\E8"

//--- e.c
const unsigned char le[] = {
#embed "u16.dat"
};
const unsigned char be[] = {
#embed "u16be.dat"
};
//--- inc.c
const unsigned char le[] = {
#embed "u16.dat"
};
#include "u16.dat"
//--- r.c
const unsigned char d[] = {
#embed "a.dat"
};
