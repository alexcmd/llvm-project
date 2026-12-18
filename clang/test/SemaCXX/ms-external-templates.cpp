// B13: cl /external:templates- (clang-cl passes -fms-external-templates-off):
// a warning in a system header, in a template that code outside the system
// headers instantiates, is reported; the header's own code stays quiet.
// RUN: %clang_cc1 -std=c++17 -fsyntax-only -Wshorten-64-to-32 %s 2>&1 | FileCheck --check-prefix=OFF --allow-empty %s
// RUN: %clang_cc1 -std=c++17 -fsyntax-only -Wshorten-64-to-32 -fms-external-templates-off %s 2>&1 | FileCheck --check-prefix=ON %s
// OFF-NOT: warning
// ON: sys.h:1:{{[0-9]+}}: warning: implicit conversion loses integer precision
// ON-NOT: sys.h:2:
// ON-NOT: sys.h:3:
# 1 "sys.h" 1 3
template <class T> int user(T t) { return t; }
template <class T> int sys(T t) { return t; }
inline int sysUse() { return sys(2LL) + static_cast<int>(sizeof(long long)); }
# 14 "ms-external-templates.cpp" 2

int h() { return user(1LL); }
