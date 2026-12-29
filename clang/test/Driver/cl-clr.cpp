// openrt CL-NO-CLR: managed code (C++/CLI) is out of scope, so /clr in all its
// forms is an error; it must never give a native object in silence. lld-link
// does the same for /CLR* options and managed objects.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr /Fo%t.obj -- %s 2>&1 | FileCheck -DOPT=/clr %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -clr -### -- %s 2>&1 | FileCheck -DOPT=/clr %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:pure -### -- %s 2>&1 | FileCheck -DOPT=/clr:pure %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:safe -### -- %s 2>&1 | FileCheck -DOPT=/clr:safe %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:netcore -### -- %s 2>&1 | FileCheck -DOPT=/clr:netcore %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:noAssembly -### -- %s 2>&1 | FileCheck -DOPT=/clr:noAssembly %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:initialAppDomain -### -- %s 2>&1 | FileCheck -DOPT=/clr:initialAppDomain %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:nostdlib -### -- %s 2>&1 | FileCheck -DOPT=/clr:nostdlib %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:nostdimport -### -- %s 2>&1 | FileCheck -DOPT=/clr:nostdimport %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:ECMAParamArray -### -- %s 2>&1 | FileCheck -DOPT=/clr:ECMAParamArray %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr:implicitKeepAlive- -### -- %s 2>&1 | FileCheck -DOPT=/clr:implicitKeepAlive- %s
// RUN: not %clang_cl --target=i686-pc-windows-msvc /c /clr /EHa -### -- %s 2>&1 | FileCheck -DOPT=/clr %s
// CHECK: error: '[[OPT]]' is not supported: this compiler generates native code only

// Once for all sources.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr -### -- %s %S/cl-eh.cpp 2>&1 | FileCheck --check-prefix=ONCE %s
// ONCE: error: '/clr' is not supported
// ONCE-NOT: is not supported

// The last of /clr and /clr- wins, with cl's D9025.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clr /clr- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// OFF: D9025 : overriding '/clr' with '/clr-'
// OFF-NOT: is not supported
// OFF: "-cc1"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /clr- /clr -### -- %s 2>&1 | FileCheck --check-prefix=ON %s
// ON-DAG: D9025 : overriding '/clr-' with '/clr'
// ON-DAG: error: '/clr' is not supported

// /clr- is fine for a C source; /clr is cl's D8045 there.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TC /clr- -### -- %s 2>&1 | FileCheck --check-prefix=C-OFF %s
// C-OFF-NOT: error
// C-OFF: "-cc1"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TC /clr -### -- %s 2>&1 | FileCheck --check-prefix=C-ON %s
// C-ON: D8045
// C-ON-NOT: is not supported

int main() { return 0; }
