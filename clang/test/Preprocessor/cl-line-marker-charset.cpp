// REQUIRES: x86-registered-target
// cl writes /E and /P line directives with the path as it is, in the execution
// character set; the output compiles (seventh review, M14: octal escapes of a
// non-ASCII path are refused by the reader).

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E -- dé/mé.cpp > e.i
// RUN: %python -c "d = open('e.i', 'rb').read(); assert b'm' + bytes.fromhex('e9') + b'.cpp' in d and b'd' + bytes.fromhex('e9') in d and b'303' not in d, d"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP /clang:-S /clang:-emit-llvm /Foe.ll -- e.i
// RUN: FileCheck %s < e.ll
// CHECK: d\E9{{.*}}h.h\00
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /utf-8 -- dé/mé.cpp > e8.i
// RUN: %python -c "d = open('e8.i', 'rb').read(); assert b'd' + bytes.fromhex('c3a9') in d and b'303' not in d, d"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP /utf-8 /clang:-S /clang:-emit-llvm /Foe8.ll -- e8.i
// RUN: FileCheck --check-prefix=U8 %s < e8.ll
// U8: d\C3\A9{{.*}}h.h\00
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /clang:-save-temps /Fost.ll -- dé/mé.cpp
// RUN: FileCheck %s < st.ll
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /clang:-fuse-line-directives -- dé/mé.cpp > l.i
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP /Zs -- l.i
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /clang:-frewrite-includes -- dé/mé.cpp > r.i
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP /Zs -- r.i
// Outside cl mode the markers are escaped as before.
// RUN: %clang_cc1 -E dé/mé.cpp | FileCheck --check-prefix=CC1 %s
// CC1: # 1 "d\303\251/m\303\251.cpp"

//--- dé/mé.cpp
#include "h.h"
extern "C" const char *f = __FILE__;
//--- dé/h.h
extern "C" const char *g = __FILE__;
