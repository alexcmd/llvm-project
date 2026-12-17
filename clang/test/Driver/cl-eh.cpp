// Note: %s must be preceded by --, otherwise it may be interpreted as a
// command-line option, e.g. on Mac where %s is commonly under /Users.

// RUN: %clang_cl /c /EHsc -### -- %s 2>&1 | FileCheck -check-prefix=EHsc %s
// EHsc: "-fcxx-exceptions"
// EHsc: "-fexceptions"

// RUN: %clang_cl /c /EHs-c- -### -- %s 2>&1 | FileCheck -check-prefix=EHs_c_ %s
// EHs_c_-NOT: "-fcxx-exceptions"
// EHs_c_-NOT: "-fexceptions"

// RUN: %clang_cl /c /EHs- /EHc- -### -- %s 2>&1 | FileCheck -check-prefix=EHs_EHc_ %s
// EHs_EHc_-NOT: "-fcxx-exceptions"
// EHs_EHc_-NOT: "-fexceptions"

// RUN: %clang_cl /c /EHs- /EHs -### -- %s 2>&1 | FileCheck -check-prefix=EHs_EHs %s
// EHs_EHs: "-fcxx-exceptions"
// EHs_EHs: "-fexceptions"

// RUN: %clang_cl /c /EHs- /EHsa -### -- %s 2>&1 | FileCheck -check-prefix=EHs_EHa %s
// EHs_EHa: "-fcxx-exceptions"
// EHs_EHa: "-fexceptions"

// RUN: %clang_cl /c /EHa /EHc -### -- %s 2>&1 | FileCheck -check-prefix=EHa_EHc %s
// EHa_EHc: "-fcxx-exceptions"
// EHa_EHc: "-fexceptions"
// EHa_EHc-NOT: "-fexternc-nounwind"

// cl 19.44: D9002 for each letter it does not know, the others apply.
// RUN: %clang_cl /c --target=x86_64-pc-windows-msvc /EHinvalid -### -- %s 2>&1 | FileCheck -check-prefix=EHinvalid %s
// EHinvalid: warning D9002 : skipping unrecognized option '/EHi'
// EHinvalid: warning D9002 : skipping unrecognized option '/EHn'
// EHinvalid: warning D9002 : skipping unrecognized option '/EHv'
// EHinvalid: warning D9002 : skipping unrecognized option '/EHl'
// EHinvalid: warning D9002 : skipping unrecognized option '/EHi'
// EHinvalid: warning D9002 : skipping unrecognized option '/EHd'
// EHinvalid-NOT: {{error(:| D8)}}
// EHinvalid: "-fasync-exceptions"

// CL-EH-MODEL: cl /clr implies /EHa; /clr /EHs- is EHa code without
// _CPPUNWIND, /clr /EHa- is off (handlers without unwinding).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clr -### -- %s 2>&1 | FileCheck -check-prefix=CLR %s
// CLR: "-fcxx-exceptions" "-fexceptions" "-fasync-exceptions"
// CLR-NOT: "-U_CPPUNWIND"
// CLR-NOT: "-fms-eh-no-unwind"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clr /EHs- -### -- %s 2>&1 | FileCheck -check-prefix=CLR_EHs_ %s
// CLR_EHs_: "-fcxx-exceptions" "-fexceptions" "-fasync-exceptions" "-U_CPPUNWIND"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clr /EHa- -### -- %s 2>&1 | FileCheck -check-prefix=CLR_EHa_ %s
// CLR_EHa_-NOT: "-fcxx-exceptions"
// CLR_EHa_: "-fms-eh-no-unwind"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clr- -### -- %s 2>&1 | FileCheck -check-prefix=CLR_ %s
// CLR_-NOT: "-fcxx-exceptions"
// CLR_: "-fms-eh-no-unwind"

// CL-EH-MODEL: clang's -f[no-]exceptions and -f[no-]cxx-exceptions given with
// /clang: decide over /EH (last of them wins): on is /EHs unless /EH chose a
// model, off is clang's "no exceptions" (no -fms-eh-no-unwind).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clang:-fexceptions -### -- %s 2>&1 | FileCheck -check-prefix=FEXC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clang:-fcxx-exceptions -### -- %s 2>&1 | FileCheck -check-prefix=FEXC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clang:-fno-exceptions /clang:-fexceptions -### -- %s 2>&1 | FileCheck -check-prefix=FEXC %s
// FEXC-NOT: {{warning(:| D9)}}
// FEXC: "-fcxx-exceptions" "-fexceptions"
// FEXC-NOT: "-fasync-exceptions"
// FEXC-NOT: "-fms-eh-no-unwind"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /clang:-fexceptions -### -- %s 2>&1 | FileCheck -check-prefix=FEXC_EHA %s
// FEXC_EHA: "-fcxx-exceptions" "-fexceptions" "-fasync-exceptions"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clang:-fno-exceptions -### -- %s 2>&1 | FileCheck -check-prefix=FNOEXC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /clang:-fno-cxx-exceptions -### -- %s 2>&1 | FileCheck -check-prefix=FNOEXC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /clang:-fexceptions /clang:-fno-exceptions -### -- %s 2>&1 | FileCheck -check-prefix=FNOEXC %s
// FNOEXC-NOT: {{warning(:| D9)}}
// FNOEXC-NOT: "-fcxx-exceptions"
// FNOEXC-NOT: "-fexceptions"
// FNOEXC-NOT: "-fms-eh-no-unwind"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /kernel /clang:-fexceptions -### -- %s 2>&1 | FileCheck -check-prefix=FNOEXC %s

// _CPPUNWIND removed before the user's /D: /D_CPPUNWIND still defines it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /D_CPPUNWIND=2 -### -- %s 2>&1 | FileCheck -check-prefix=UDEF %s
// UDEF: "-U_CPPUNWIND"
// UDEF-SAME: "-D" "_CPPUNWIND=2"

// cl: a file with #pragma system_header is external only with
// /external:W<n> (-fms-pragma-system-header-not-external without one).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:I %S -### -- %s 2>&1 | FileCheck -check-prefix=EXTI %s
// EXTI: warning D9007 : '/external:I' requires '/external:W'; option ignored
// EXTI: "-fms-pragma-system-header-not-external"
// EXTI: "-isystem"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:I %S /external:W0 -### -- %s 2>&1 | FileCheck -check-prefix=EXTW %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:I %S /external:W3 -### -- %s 2>&1 | FileCheck -check-prefix=EXTW %s
// EXTW-NOT: "-fms-pragma-system-header-not-external"
// EXTW: "-isystem"

// c with /EHa or without a model: C4297 only (no codegen effect).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHac -### -- %s 2>&1 | FileCheck -check-prefix=CNOTHROW %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX -### -- %s 2>&1 | FileCheck -check-prefix=CNOTHROW %s
// CNOTHROW-NOT: "-fexternc-nounwind"
// CNOTHROW: "-fms-externc-nothrow-warning"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc -### -- %s 2>&1 | FileCheck -check-prefix=CEHSC %s
// CEHSC: "-fexternc-nounwind"
// CEHSC-NOT: "-fms-externc-nothrow-warning"
