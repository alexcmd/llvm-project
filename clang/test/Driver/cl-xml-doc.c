// CL-XML-DOC: /doc names the .xdc file (cl 14.51, observed): <stem>.xdc in
// the current directory whatever /Fo says, /doc<dir>\ <dir>\<stem>.xdc,
// /doc<file> <file> (.xdc added without an extension).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /doc /Foout\ -- %s 2>&1 | FileCheck --check-prefix=CWD %s
// CWD: "-fms-xml-doc-file=cl-xml-doc.xdc"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docx -- %s 2>&1 | FileCheck --check-prefix=FILE %s
// FILE: "-fms-xml-doc-file=x.xdc"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docx.y -- %s 2>&1 | FileCheck --check-prefix=EXT %s
// EXT: "-fms-xml-doc-file=x.y"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docout\ -- %s 2>&1 | FileCheck --check-prefix=DIR %s
// DIR: "-fms-xml-doc-file=out{{[/\\]+}}cl-xml-doc.xdc"

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docx.xdc -- %s %s 2>&1 | FileCheck --check-prefix=MULTI %s
// MULTI: D8036 : '/docx.xdc' not allowed with multiple source files
// MULTI-NOT: -fms-xml-doc-file

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docout\ -- %s %s 2>&1 | FileCheck --check-prefix=MULTIDIR %s
// MULTIDIR-NOT: error
// MULTIDIR: "-fms-xml-doc-file=out{{[/\\]+}}cl-xml-doc.xdc"

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -### /TP /doc /Zs -- %s 2>&1 | FileCheck --check-prefix=ZS %s
// ZS: D8016

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /TP /doc /P -- %s 2>&1 | FileCheck --check-prefix=PP %s
// PP-NOT: -fms-xml-doc-file

// CL-PP-C: /c with /P, /E or /EP is silent in cl.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /doc /P -- %s 2>&1 | FileCheck --check-prefix=CPP %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /P -- %s 2>&1 | FileCheck --check-prefix=CPP %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /E -- %s 2>&1 | FileCheck --check-prefix=CPP %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /EP -- %s 2>&1 | FileCheck --check-prefix=CPP %s
// CPP-NOT: argument unused
// CPP-NOT: -fms-xml-doc-file

// /doc: is the name ":" for cl (C4632 from the frontend, ms-xml-doc.cpp).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /doc: -- %s 2>&1 | FileCheck --check-prefix=COLON %s
// COLON: "-fms-xml-doc-file=:.xdc"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TC /doc -- %s 2>&1 | FileCheck --check-prefix=C %s
// C: D9032 : '-doc' : XML documentation comments are not supported by the C compiler
// C-NOT: -fms-xml-doc-file

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /c /TP /docx.xdc /docw.xdc -- %s 2>&1 | FileCheck --check-prefix=TWICE %s
// TWICE: D9025
// TWICE: "-fms-xml-doc-file=w.xdc"
