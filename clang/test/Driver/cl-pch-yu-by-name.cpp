// CL-DX-YU-BY-NAME: cl 19.44 /Yu<h> does not open <h>: it skips the source up
// to the first #include whose name equals <h> (case-insensitive, quotes or
// angle brackets), without opening the headers before it, and loads the .pch.
// DirectX samples: util\DXSample.cpp uses the stdafx.h of its parent
// directory, which is not an include directory. "sub/stdafx.h" does not match
// (C1010). Beyond cl, another spelling of a through header that is found
// still matches.

// REQUIRES: x86-registered-target
// RUN: rm -rf %t && split-file %s %t
// RUN: cd %t && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Ycstdafx.h /Fpout.pch /Fostdafx.obj -- stdafx.cpp
// RUN: cd %t && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /WX /Yustdafx.h /Fpout.pch /Fouser.obj -- util/user.cpp
// RUN: cd %t && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /WX /Yustdafx.h /Fpout.pch /Foupper.obj -- util/upper.cpp
// RUN: cd %t && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /WX /Yustdafx.h /Fpout.pch /Foangled.obj -- util/angled.cpp
// RUN: cd %t && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /WX /Yustdafx.h /Fpout.pch /Fomissing.obj -- util/missing-before.cpp
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yustdafx.h /Fpout.pch /Fosub.obj -- util/sub.cpp 2>&1 | FileCheck --check-prefix=NOTSEEN %s
// NOTSEEN: sub.cpp(3,1): fatal error: unexpected end of file while looking for precompiled header. Did you forget to add '#include "stdafx.h"' to your source?

// F246: the same without any .pch, and for a /Yu without a name. With the
// #include it is the missing .pch that stops the compile; /FI of another
// header is not that #include.
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yustdafx.h /Fpnone.pch /Fosub.obj -- util/sub.cpp 2>&1 | FileCheck --check-prefix=NOTSEEN %s
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yustdafx.h /Fpnone.pch /FIother.h /Fosub.obj -- util/sub.cpp 2>&1 | FileCheck --check-prefix=NOTSEEN %s
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yu /Fpnone.pch /Fosub.obj -- util/sub.cpp 2>&1 | FileCheck --check-prefix=NONAME %s
// NONAME: sub.cpp(3,1): fatal error: unexpected end of file while looking for precompiled header. Did you forget to add '#include ""' to your source?
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yustdafx.h /Fpnone.pch /Foupper.obj -- util/upper.cpp 2>&1 | FileCheck --check-prefix=NOPCH %s
// RUN: cd %t && not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /Yustdafx.h /Fpnone.pch /Foangled.obj -- util/angled.cpp 2>&1 | FileCheck --check-prefix=NOPCH %s
// NOPCH-NOT: unexpected end of file
// NOPCH: none.pch

// From the source directory, where no stdafx.h is reachable at all (the
// .pch still checks that its input file exists, a limit cl does not have).
// RUN: cd %t/util && %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /c /WX /Yustdafx.h /Fp../out.pch /Fouser3.obj -- user.cpp

//--- stdafx.h
#pragma once
int from_pch();
//--- other.h
int other();
//--- stdafx.cpp
#include "stdafx.h"
//--- util/user.cpp
#include "stdafx.h"
int use() { return from_pch(); }
//--- util/upper.cpp
#include "STDAFX.H"
int use() { return from_pch(); }
//--- util/angled.cpp
#include <stdafx.h>
int use() { return from_pch(); }
//--- util/missing-before.cpp
#include "nonexistent.h"
#include "stdafx.h"
int use() { return from_pch(); }
//--- util/sub.cpp
#include "sub/stdafx.h"
int use() { return from_pch(); }
