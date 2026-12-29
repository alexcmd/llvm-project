// F251: the shape of the diagnostics of clang-cl is cl's: file(line) without a column, no caret line,
// no count, C1xxx as "fatal error" that end the compilation, 100 errors at most, the file name as given.
// RUN: rm -rf %t && split-file %s %t && cd %t

// C1083 ends the compilation: nothing of what follows in the file is reported.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs missing.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=C1083 %s
// C1083: missing.cpp(1): fatal error C1083: Cannot open include file: 'no_such_header_f251.h': No such file or directory

// With /FC the file is named by its full path.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /FC missing.cpp 2>&1 | FileCheck --check-prefix=FC %s
// FC: {{[A-Za-z]:[\\/].*}}missing.cpp(1): fatal error C10{{83}}: Cannot open include file: 'no_such_header_f251.h': No such file or directory

// /diagnostics:column and /diagnostics:caret: a column, and the source line with '^' under it.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /diagnostics:column missing.cpp 2>&1 | FileCheck --check-prefix=COLUMN %s
// COLUMN: missing.cpp(1,10): fatal error C10{{83}}: Cannot open include file: 'no_such_header_f251.h': No such file or directory
// COLUMN-NOT: ^
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /diagnostics:caret undeclared.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=CARET %s
// CARET: undeclared.cpp(1,18): error C2065: 'y': undeclared identifier
// CARET-NEXT: int f() { return y; }
// CARET-NEXT: {{ +}}^{{$}}

// cl stops after 100 errors: the 101st, then C1003 at its place.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs many.cpp 2>&1 | FileCheck --implicit-check-not={{[0-9]+,[0-9]+\)}} --implicit-check-not={{\[[-W]}} --implicit-check-not=generated --implicit-check-not='{{ +\|}}' --check-prefix=LIMIT %s
// LIMIT-COUNT-101: many.cpp({{[0-9]+}}): error C2065: 'x{{[0-9]+}}': undeclared identifier
// LIMIT: many.cpp(101): fatal error C1003: error count exceeds 100; stopping compilation

// -fno-ms-cl-diagnostics: clang's own form.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -fno-ms-cl-diagnostics undeclared.cpp 2>&1 | FileCheck --check-prefix=OWN %s
// OWN: undeclared.cpp(1,18): error: use of undeclared identifier 'y'
// OWN: 1 error generated.

//--- missing.cpp
#include "no_such_header_f251.h"
int f() { return y; }

//--- undeclared.cpp
int f() { return y; }

//--- many.cpp
int a1 = x1;
int a2 = x2;
int a3 = x3;
int a4 = x4;
int a5 = x5;
int a6 = x6;
int a7 = x7;
int a8 = x8;
int a9 = x9;
int a10 = x10;
int a11 = x11;
int a12 = x12;
int a13 = x13;
int a14 = x14;
int a15 = x15;
int a16 = x16;
int a17 = x17;
int a18 = x18;
int a19 = x19;
int a20 = x20;
int a21 = x21;
int a22 = x22;
int a23 = x23;
int a24 = x24;
int a25 = x25;
int a26 = x26;
int a27 = x27;
int a28 = x28;
int a29 = x29;
int a30 = x30;
int a31 = x31;
int a32 = x32;
int a33 = x33;
int a34 = x34;
int a35 = x35;
int a36 = x36;
int a37 = x37;
int a38 = x38;
int a39 = x39;
int a40 = x40;
int a41 = x41;
int a42 = x42;
int a43 = x43;
int a44 = x44;
int a45 = x45;
int a46 = x46;
int a47 = x47;
int a48 = x48;
int a49 = x49;
int a50 = x50;
int a51 = x51;
int a52 = x52;
int a53 = x53;
int a54 = x54;
int a55 = x55;
int a56 = x56;
int a57 = x57;
int a58 = x58;
int a59 = x59;
int a60 = x60;
int a61 = x61;
int a62 = x62;
int a63 = x63;
int a64 = x64;
int a65 = x65;
int a66 = x66;
int a67 = x67;
int a68 = x68;
int a69 = x69;
int a70 = x70;
int a71 = x71;
int a72 = x72;
int a73 = x73;
int a74 = x74;
int a75 = x75;
int a76 = x76;
int a77 = x77;
int a78 = x78;
int a79 = x79;
int a80 = x80;
int a81 = x81;
int a82 = x82;
int a83 = x83;
int a84 = x84;
int a85 = x85;
int a86 = x86;
int a87 = x87;
int a88 = x88;
int a89 = x89;
int a90 = x90;
int a91 = x91;
int a92 = x92;
int a93 = x93;
int a94 = x94;
int a95 = x95;
int a96 = x96;
int a97 = x97;
int a98 = x98;
int a99 = x99;
int a100 = x100;
int a101 = x101;
int a102 = x102;
int a103 = x103;
int a104 = x104;
int a105 = x105;
