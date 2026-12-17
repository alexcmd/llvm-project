/// cl is silent about options that only matter to a link or a PCH under /c.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Fea.exe /Fma.map /MP /Fpa.pch /FRa.sbr -### -- %s 2>&1 | FileCheck --check-prefix=QUIET %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### %s /link /debug 2>&1 | FileCheck --check-prefix=QUIET %s
// QUIET-NOT: warning
// QUIET: "-cc1"
// QUIET-NOT: warning

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Fia.i -### -- %s 2>&1 | FileCheck --check-prefix=FI %s
// FI-NOT: argument unused
// FI: D9007 : '/Fi' requires '/P'; option ignored
// FI-NOT: argument unused

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c foo.lib -### -- %s 2>&1 | FileCheck --check-prefix=LIB %s
// LIB: D9027 : source file 'foo.lib' ignored

/// The linker has no /guard:cf- and /guard:ehcont-; the last one counts.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /guard:cf /guard:cf- /guard:ehcont- -### -- %s 2>&1 | FileCheck --check-prefix=NOGUARD %s
// NOGUARD-NOT: "-guard:
