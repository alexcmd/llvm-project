// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=compiler -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s -DSECTION=.CRT$XCC
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=lib -emit-obj -o %t.obj %s
// RUN: llvm-readobj -r %t.obj | FileCheck %s -DSECTION=.CRT$XCL
// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++17 -DSEG=\".CRT\$XCM\" -emit-obj -o %t.obj %s
