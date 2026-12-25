// CL-PREDEF-SET: a precompiled header made with another /W level is used, and
// the current level counts (cl 14.51: C4652, a warning). An option macro that
// only the current compilation has (/guard:cf) is not reported.

// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /W3 /Ycpre.h /Fp%t/p.pch /Fo%t/c.obj /I%t -- %t/create.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /W4 /Yupre.h /Fp%t/p.pch /Fo%t/u.obj /I%t -- %t/use.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /W3 /WX /guard:cf /Yupre.h /Fp%t/p.pch /Fo%t/u.obj /I%t \
// RUN:   -DGUARD -- %t/use.cpp

//--- pre.h
inline int pre() { return 1; }
//--- create.cpp
#include "pre.h"
//--- use.cpp
#include "pre.h"
int x = pre();
#ifdef GUARD
static_assert(_CONTROL_FLOW_GUARD == 1, "");
#else
static_assert(_MSVC_WARNING_LEVEL == 4, "");
#endif
