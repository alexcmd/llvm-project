// CL-RTC: the letters of cl /RTC (observed, cl 14.51): 1 is s and u, the letters
// of all options add up, another letter is D9002 and the rest applies.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /RTC1 -### -- %s 2>&1 | FileCheck --check-prefix=SU %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /RTCsu -### -- %s 2>&1 | FileCheck --check-prefix=SU %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /RTCs /RTCu -### -- %s 2>&1 | FileCheck --check-prefix=SU %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /GZ -### -- %s 2>&1 | FileCheck --check-prefix=SU %s
// SU-NOT: D9002
// SU: "-fms-runtime-checks=3"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /RTCs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// S: "-fms-runtime-checks=1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /RTCu -### -- %s 2>&1 | FileCheck --check-prefix=U %s
// U: "-fms-runtime-checks=2"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /RTCc -### -- %s 2>&1 | FileCheck --check-prefix=C %s
// C-NOT: warning
// C: "-fms-runtime-checks=4"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /RTC1 /RTCc -### -- %s 2>&1 | FileCheck --check-prefix=ALL %s
// ALL: "-fms-runtime-checks=7"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /RTCsx -### -- %s 2>&1 | FileCheck --check-prefix=UNKNOWN %s
// UNKNOWN: D9002 : ignoring unknown option '/RTCx'
// UNKNOWN: "-fms-runtime-checks=1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /RTC -### -- %s 2>&1 | FileCheck --check-prefix=EMPTY %s
// EMPTY: D9002 : ignoring unknown option '/RTC'
// EMPTY-NOT: "-fms-runtime-checks
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Od -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// NONE-NOT: "-fms-runtime-checks
