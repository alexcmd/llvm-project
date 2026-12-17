// Options that cl documents and that were taken for other ones or skipped
// with D9002.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /openmp:llvm -- %s 2>&1 | FileCheck --check-prefix=OPENMP %s
// OPENMP-NOT: warning
// OPENMP: "-fopenmp"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qpar /Qpar- /Qspectre- -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// OFF-NOT: warning
// OFF-NOT: remark

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qspectre-jmp -Rcl-spectre-gap -- %s 2>&1 | FileCheck --check-prefix=JMP %s
// JMP-NOT: warning
// JMP: remark: '/Qspectre-jmp' accepted without effect

// /FAc writes <name>.cod, unless /Fa names an extension.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /FAc -- %s 2>&1 | FileCheck --check-prefix=COD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /FAcs /Faout.d/ -- %s 2>&1 | FileCheck --check-prefix=CODDIR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /FAc /Fax.lst -- %s 2>&1 | FileCheck --check-prefix=LST %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /FAc /FAs -- %s 2>&1 | FileCheck --check-prefix=ASM %s
// COD: "-o" "cl-options-openmp-llvm-fac.cod"
// CODDIR: "-o" "out.d/cl-options-openmp-llvm-fac.cod"
// LST: "-o" "x.lst"
// ASM: "-o" "cl-options-openmp-llvm-fac.asm"
