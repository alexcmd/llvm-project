// F150: cl.exe accepts a PCH at /Yu whatever the time stamps of its inputs
// (a restore or copy can move them back); clang-cl /Yc records no time stamps,
// so /Yu does not reject the PCH ("has been modified since the precompiled
// header was built"). A header whose size changed is still rejected.

// RUN: rm -rf %t-dir && mkdir -p %t-dir
// RUN: cp %S/Inputs/cl-pch-timestamp/pch.h %S/Inputs/cl-pch-timestamp/pch.cpp %t-dir
// RUN: cp %s %t-dir/use.cpp
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /c /Ycpch.h /Fp%t-dir/pch.pch /Fo%t-dir/pch.obj -- %t-dir/pch.cpp
// RUN: llvm-bcanalyzer -dump %t-dir/pch.pch | FileCheck --check-prefix=BITCODE %s

// Older time stamps on the /Yc source and the header: the PCH is used.
// RUN: touch -m -a -t 201008011501 %t-dir/pch.cpp %t-dir/pch.h
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /c /Yupch.h /Fp%t-dir/pch.pch /Fo%t-dir/use.obj -- %t-dir/use.cpp
// Newer time stamp on the header: the PCH is used.
// RUN: touch -m -a -t 203008011501 %t-dir/pch.h
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /c /Yupch.h /Fp%t-dir/pch.pch /Fo%t-dir/use.obj -- %t-dir/use.cpp

// The header grew: still rejected.
// RUN: echo "// grown" >> %t-dir/pch.h
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /c /Yupch.h /Fp%t-dir/pch.pch /Fo%t-dir/use.obj -- %t-dir/use.cpp 2>&1 | FileCheck --check-prefix=SIZE %s

// clang mode keeps the time stamps.
// RUN: cp %S/Inputs/cl-pch-timestamp/pch.h %t-dir/pch.h
// RUN: %clang --target=x86_64-pc-windows-msvc -x c++-header %t-dir/pch.h -o %t-dir/gnu.pch
// RUN: touch -m -a -t 201008011501 %t-dir/pch.h
// RUN: not %clang --target=x86_64-pc-windows-msvc -fsyntax-only -include-pch %t-dir/gnu.pch %t-dir/use.cpp 2>&1 | FileCheck --check-prefix=MTIME %s

#include "pch.h"
int main() { return pv(); }

// BITCODE: <INPUT_FILE abbrevid={{.*}} op0={{.*}} op1={{.*}} op2={{[0]}}
// SIZE: fatal error: file '{{.*}}pch.h' has been modified since the precompiled header '{{.*}}pch.pch' was built
// SIZE: note: size changed
// MTIME: fatal error: file '{{.*}}pch.h' has been modified since the precompiled header '{{.*}}gnu.pch' was built
// MTIME: note: mtime changed
