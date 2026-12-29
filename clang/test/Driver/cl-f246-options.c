// F246: options that cl 14.51 checks on the command line (observed with the
// x64, x86 and ARM64 cl): the message, whether compilation goes on, the effect.

// DEFINE: %{cl} = %clang_cl --target=x86_64-pc-windows-msvc /c -###

// /cbstring needs a /GF of its own; the last of /cbstring[-] counts.
// RUN: %{cl} /cbstring /cbstring -- %s 2>&1 | FileCheck --check-prefix=CB %s
// RUN: %{cl} /cbstring /O2 -- %s 2>&1 | FileCheck --check-prefix=CB %s
// RUN: %{cl} /GF /cbstring /GF- -- %s 2>&1 | FileCheck --check-prefix=CB %s
// CB: warning D9007 : '/cbstring' requires '/GF'; option ignored
// CB-NOT: D9007
// RUN: %{cl} /cbstring- -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// Its effect is missing: said, not silent.
// RUN: %{cl} /WX /cbstring /GF -- %s 2>&1 | FileCheck --check-prefix=CBGF %s
// CBGF-NOT: D90
// CBGF: remark: '/cbstring' accepted without effect: string literals stay in .rdata
// RUN: %{cl} /cbstring /cbstring- -- %s 2>&1 | FileCheck --check-prefix=CBOVER %s
// CBOVER-NOT: D9007
// CBOVER: warning D9025 : overriding '/cbstring' with '/cbstring-'
// CBOVER-NOT: D9007
// RUN: %{cl} /cbstring- /cbstring -- %s 2>&1 | FileCheck --check-prefix=CBLAST %s
// CBLAST-NOT: D9025
// CBLAST: warning D9007 : '/cbstring' requires '/GF'; option ignored

// /C, once for several.
// RUN: %{cl} /C /C -- %s 2>&1 | FileCheck --check-prefix=C %s
// C: warning D9007 : '/C' requires '/E, /EP or /P'; option ignored
// C-NOT: D9007
// C-NOT: "-C"
// RUN: %{cl} /C /E -- %s 2>&1 | FileCheck --check-prefix=CE %s
// RUN: %{cl} /C /EP -- %s 2>&1 | FileCheck --check-prefix=CE %s
// CE-NOT: D9007
// CE: "-C"

// The letters of /FA are c, s and u. The listing is written either way.
// RUN: %{cl} /FASTFAIL -- %s 2>&1 | FileCheck --check-prefix=FA -DOPT=FASTFAIL %s
// RUN: %{cl} /FAS -- %s 2>&1 | FileCheck --check-prefix=FA -DOPT=FAS %s
// RUN: %{cl} /FA- -- %s 2>&1 | FileCheck --check-prefix=FA -DOPT=FA- %s
// FA: warning D9015 : invalid assembly listing configuration '/[[OPT]]'
// FA: "-S"
// RUN: %{cl} /FAx /FAs -- %s 2>&1 | FileCheck --check-prefix=FAOVER %s
// FAOVER: warning D9025 : overriding '/FAx' with '/FAs'
// FAOVER-NOT: D9015
// RUN: %{cl} /FA /FA -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /FAcsu -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /FAs /P -- %s 2>&1 | FileCheck --check-prefix=SILENT %s

// /Qpar-report, /Qvec-report: 1 and 2. /favor depends on the target.
// RUN: %{cl} /Qpar-report:1 /Qpar-report:2 /Qvec-report:1 /Qvec-report:2 -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /favor:blend -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /favor:AMD64 -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /favor:INTEL64 -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /favor:ATOM -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// SILENT-NOT: {{warning|error|remark}}
// SILENT: "-cc1"
// RUN: %{cl} /Qpar-report /Qvec-report:0 /Qvec-report:3 /favor /favor: /favor:x /favor:amd64 /favor:blend -- %s 2>&1 | FileCheck --check-prefix=UNK %s
// UNK-NOT: D9025
// UNK: warning D9002 : {{.*}} '/Qpar-report'
// UNK: warning D9002 : {{.*}} '/Qvec-report:0'
// UNK: warning D9002 : {{.*}} '/Qvec-report:3'
// UNK: warning D9002 : {{.*}} '/favor'
// UNK: warning D9002 : {{.*}} '/favor:'
// UNK: warning D9002 : {{.*}} '/favor:x'
// UNK: warning D9002 : {{.*}} '/favor:amd64'
// UNK-NOT: warning
// UNK: "-cc1"
// RUN: %clang_cl --target=i686-pc-windows-msvc /c -### /favor:blend /favor:AMD64 -- %s 2>&1 | FileCheck --check-prefix=UNK32 %s
// UNK32-NOT: '/favor:blend'
// UNK32: warning D9002 : {{.*}} '/favor:AMD64'
// RUN: %clang_cl --target=arm64-pc-windows-msvc /c -### /favor:blend -- %s 2>&1 | FileCheck --check-prefix=UNKARM %s
// UNKARM: warning D9002 : {{.*}} '/favor:blend'
// RUN: not %{cl} /options:strict /favor -- %s 2>&1 | FileCheck --check-prefix=STRICT %s
// STRICT: error D8043 : {{.*}}'/favor'

// RUN: %{cl} /Yd -- %s 2>&1 | FileCheck --check-prefix=YD %s
// YD: warning D9035 : option 'Yd' has been deprecated and will be removed in a future release
// YD-NOT: warning

// The C front end does not know the name, the C++ one does.
// RUN: not %{cl} /d1aliasParseTrees- -- %s 2>&1 | FileCheck --check-prefix=ALIAS %s
// ALIAS: c1: fatal error C1007: unrecognized flag '-aliasParseTrees-' in 'c1'
// RUN: %{cl} /TP /d1aliasParseTrees- -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %{cl} /TP /d1aliasParseTrees -- %s 2>&1 | FileCheck --check-prefix=SILENT %s

// RUN: not %{cl} /vd -- %s 2>&1 | FileCheck --check-prefix=VD %s
// RUN: not %{cl} /vd-1 -- %s 2>&1 | FileCheck --check-prefix=VD %s
// VD: error D8004 : '/vd' requires an argument
// RUN: not %{cl} /vd1x -- %s 2>&1 | FileCheck --check-prefix=VDX %s
// VDX: error D8021 : {{.*}}'/vd1x'
// RUN: %{cl} /vd3 -- %s 2>&1 | FileCheck --check-prefix=VD3 %s
// VD3: warning D9014 : invalid value '3' for '/vd'; assuming '0'
// VD3: "-vtordisp-mode=0"
// RUN: not %{cl} /vd3 /vd1 -- %s 2>&1 | FileCheck --check-prefix=VD01 %s
// VD01: error D8016 : '/vd0' and '/vd1' command-line options are incompatible
// RUN: %{cl} /vd01 /vd1 -- %s 2>&1 | FileCheck --check-prefix=SILENT %s

// /wd, /we, /wo and /w1../w4 take the number from the next argument too, but
// not an option. Another level is an unknown option.
// RUN: %{cl} /W4 /wd 4101 /w1 4100 -- %s 2>&1 | FileCheck --check-prefix=SEP %s
// SEP-NOT: {{warning|error}} D
// SEP: "-Wno-cl-C4101"
// SEP-SAME: "-Wunused-parameter"
// RUN: not %{cl} /we a.c -- %s 2>&1 | FileCheck --check-prefix=SEPX %s
// SEPX: error D8021 : {{.*}}'/wea.c'
// RUN: not %{cl} /wd /W4 -- %s 2>&1 | FileCheck --check-prefix=SEPOPT %s
// SEPOPT: error D8004 : '/wd' requires an argument
// RUN: %{cl} /w5 /w04101 /w54101 -- %s 2>&1 | FileCheck --check-prefix=WL %s
// WL: warning D9002 : {{.*}} '/w5'
// WL: warning D9002 : {{.*}} '/w04101'
// WL: warning D9002 : {{.*}} '/w54101'
// One message per command line, not one per source file.
// RUN: %{cl} /wd99 -- %s %s 2>&1 | FileCheck --check-prefix=ONCE %s
// ONCE: warning D9014 : invalid value '99' for '/wd'; assuming '5999'
// ONCE-NOT: D9014

// /Wall is -Weverything without the missing-prototype warnings, which cl has
// not at any level; by name they stay.
// RUN: %{cl} /Wall -- %s 2>&1 | FileCheck --check-prefix=WALL %s
// WALL: "-Weverything" "-Wno-missing-prototypes" "-Wno-missing-variable-declarations"
// RUN: %{cl} /Wall -Wmissing-prototypes -- %s 2>&1 | FileCheck --check-prefix=WALLN %s
// WALLN-NOT: "-Wno-missing-prototypes"
// WALLN: "-Wmissing-prototypes"

int f(void) { return 0; }
