// CL-SPECTRE: /Qspectre-load and /Qspectre-load-cf are function attributes
// for the X86 backend; __declspec(spectre(nomitigation)) drops them, not the
// /Qspectre-jmp one (cl 14.51, observed).
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-spectre=load \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,LOAD %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-spectre=load-cf \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefixes=CHECK,CF %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-spectre-jmp \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefix=JMP %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefix=NONE %s

int g;

// CHECK: define dso_local {{.*}}@on() [[ON:#[0-9]+]]
// JMP: define dso_local {{.*}}@on() [[JON:#[0-9]+]]
int on(void) { return g; }

// CHECK: define dso_local {{.*}}@off() [[OFF:#[0-9]+]]
// JMP: define dso_local {{.*}}@off() [[JON]]
__declspec(spectre(nomitigation)) int off(void) { return g; }

// LOAD: attributes [[ON]] = {{{.*}}"ms-spectre-load"="all"
// CF: attributes [[ON]] = {{{.*}}"ms-spectre-load"="cf"
// CHECK-NOT: attributes [[OFF]] = {{{.*}}ms-spectre-load
// JMP: attributes [[JON]] = {{{.*}}"ms-spectre-jmp"
// NONE-NOT: "ms-spectre
