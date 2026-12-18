// CL-SPECTRE: /Qspectre, /Qspectre-load, /Qspectre-load-cf: the last of
// them and /Qspectre- wins (D9025 for a change); /Qspectre-jmp goes with any
// of them, x64 only (cl 14.51, observed).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qspectre -- %s 2>&1 | FileCheck --check-prefix=V1 %s
// V1-NOT: remark
// V1: "-fms-spectre=v1"
// V1-NOT: -fms-spectre-jmp

// RUN: %clang_cl --target=i686-pc-windows-msvc -### /c /Qspectre-load -- %s 2>&1 | FileCheck --check-prefix=LOAD %s
// LOAD: "-fms-spectre=load"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qspectre-load /Qspectre-load-cf -- %s 2>&1 | FileCheck --check-prefix=CF %s
// CF: warning D9025 : overriding '/Qspectre-load' with '/Qspectre-load-cf'
// CF: "-fms-spectre=load-cf"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qspectre /Qspectre- -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// OFF: warning D9025 : overriding '/Qspectre' with '/Qspectre-'
// OFF-NOT: -fms-spectre

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /Qspectre-jmp /Qspectre /Qspectre-jmp -- %s 2>&1 | FileCheck --check-prefix=JMP %s
// JMP-NOT: D9025
// JMP: "-fms-spectre=v1"
// JMP-SAME: "-fms-spectre-jmp"

// RUN: %clang_cl --target=i686-pc-windows-msvc -### /c /Qspectre-jmp -- %s 2>&1 | FileCheck --check-prefix=JMP32 %s
// JMP32-NOT: remark
// JMP32-NOT: -fms-spectre

// RUN: %clang_cl --target=aarch64-pc-windows-msvc -### /c /Qspectre -- %s 2>&1 | FileCheck --check-prefix=ARM %s
// ARM: remark: '/Qspectre' accepted without effect
// ARM-NOT: -fms-spectre
