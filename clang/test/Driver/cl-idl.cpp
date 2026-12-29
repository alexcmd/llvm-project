// Note: %s must be preceded by --, otherwise it may be interpreted as a
// command-line option, e.g. on Mac where %s is commonly under /Users.

// cl 14.51 (measured) reads a file of an unrecognized extension under /E as C, so
// __cplusplus is not defined; /TP makes it C++ (PR40140 had clang-cl read it as C++).

// Use a plain .cpp extension first.
// RUN: %clang_cl /E -- %s | FileCheck --check-prefix=CPP %s

// Copy to use .idl as the extension.
// RUN: cp %s %t.idl
// RUN: %clang_cl /E -- %t.idl | FileCheck --check-prefix=IDL %s
// RUN: %clang_cl /E /TP -- %t.idl | FileCheck --check-prefix=CPP %s
// IDL-NOT: IsCPlusPlus

#ifdef __cplusplus
struct IsCPlusPlus {};
#endif

// CPP: struct IsCPlusPlus {};
