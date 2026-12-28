// REQUIRES: system-windows
// F50: cl 19.51 /FC takes the full path of a #line name from the system: three or
// more separators at the beginning become three, two stay, one gets the drive.

// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /Zs /FC -- %s 2>&1 | FileCheck %s

#line 1 "\\\\srv\\two.cpp"
int a = nope;
// CHECK: {{^}}\\srv\two.cpp(1,9): error:
#line 1 "\\\\\\srv\\three.cpp"
int b = nope;
// CHECK: {{^}}\\\srv\three.cpp(1,9): error:
#line 1 "\\\\\\\\\\srv\\d\\..\\five.cpp"
int c = nope;
// CHECK: {{^}}\\\srv\five.cpp(1,9): error:
#line 1 "\\srv\\one.cpp"
int d = nope;
// CHECK: {{^[A-Za-z]}}:\srv\one.cpp(1,9): error:
